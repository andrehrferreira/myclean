// The tray's reading of governor.status, the parameters of the owner's governor requests and the
// toasts of governor notifications (governor spec, "Rate-Limited Owner Notifications").

#include "core/tray_model/governor.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "core/model/result.hpp"
#include "core/tray_model/replies.hpp"
#include "tray_model_test_support.hpp"

namespace myclean::tray_model {
namespace {

using testing::governor_notification_json;
using testing::governor_status_json;
using testing::Json;

GovernorStatus status_with(Json notifications) {
  Result<GovernorStatus> status =
      parse_governor_status(governor_status_json(std::move(notifications)));
  EXPECT_TRUE(status.has_value()) << status.error().message;
  return status.value_or(GovernorStatus{});
}

TEST(GovernorStatusTest, ParsesTheServiceShape) {
  const Result<GovernorStatus> status = parse_governor_status(governor_status_json(
      Json::array({governor_notification_json(4, 1000, 300, "bigjob.exe", "suspend")})));
  ASSERT_TRUE(status.has_value()) << status.error().message;
  EXPECT_EQ(status->mode, "act");
  EXPECT_FALSE(status->paused_until);
  EXPECT_TRUE(status->pressure);
  EXPECT_FALSE(status->clearing);
  EXPECT_EQ(status->reasons, std::vector<std::string>{"cpu"});
  EXPECT_TRUE(status->game_mode);
  EXPECT_EQ(status->game_override, "auto");
  EXPECT_EQ(status->build_cpu_percent, 40);
  ASSERT_EQ(status->games.size(), 1U);
  EXPECT_EQ(status->games[0].image, "title.exe");
  EXPECT_EQ(status->games[0].reason, "library_root");
  ASSERT_EQ(status->trees.size(), 1U);
  EXPECT_EQ(status->trees[0].root, (GovernorProcess{.pid = 300, .created = 300000}));
  EXPECT_EQ(status->trees[0].step, "ecoqos");
  ASSERT_EQ(status->notifications.size(), 1U);
  const GovernorNotification& notification = status->notifications[0];
  EXPECT_EQ(notification.id, 4);
  EXPECT_EQ(notification.time, from_unix_seconds(1000));
  EXPECT_EQ(notification.root, (GovernorProcess{.pid = 300, .created = 300000}));
  EXPECT_EQ(notification.image, "bigjob.exe");
  EXPECT_EQ(notification.process_class, "default");
  EXPECT_EQ(notification.step, "suspend");
  EXPECT_EQ(notification.reason, "cpu");
  EXPECT_EQ(notification.members, 3);
  ASSERT_EQ(status->events.size(), 2U);
  EXPECT_EQ(status->events[0].kind, "apply_step");
  EXPECT_EQ(status->events[0].step, "ecoqos");
  EXPECT_FALSE(status->events[1].step);
  EXPECT_EQ(status->events[1].detail, "game mode on (override auto)");
}

TEST(GovernorStatusTest, ReadsAPauseAndRejectsAMalformedReply) {
  Json paused = governor_status_json();
  paused["paused_until"] = 4600;
  const Result<GovernorStatus> status = parse_governor_status(paused);
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(status->paused_until, from_unix_seconds(4600));

  Json broken = governor_status_json();
  broken.erase("game_mode");
  const Result<GovernorStatus> refused = parse_governor_status(broken);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, Errc::invalid_data);
}

TEST(GovernorStatusTest, ParamsMatchTheMethods) {
  EXPECT_EQ(governor_choose_params(GovernorProcess{.pid = 300, .created = 300000}, "allow_once"),
            (Json{{"pid", 300}, {"created", 300000}, {"choice", "allow_once"}}));
  EXPECT_EQ(governor_pause_params(std::chrono::minutes{60}), (Json{{"minutes", 60}}));
  EXPECT_EQ(governor_game_mode_params("off"), (Json{{"override", "off"}}));
  EXPECT_EQ(governor_user_state_params(
                UserStateReading{.state = "running_d3d_full_screen", .foreground_pid = 900}),
            (Json{{"state", "running_d3d_full_screen"}, {"foreground_pid", 900}}));
}

TEST(GovernorToastTest, SaysWhatWasDoneAndWhereToAnswer) {
  const GovernorToast suspended = governor_toast(
      status_with(Json::array({governor_notification_json(1, 1000, 300, "bigjob.exe", "suspend")}))
          .notifications[0]);
  EXPECT_EQ(suspended.title, "MyClean suspended bigjob.exe");
  EXPECT_NE(suspended.detail.find("3 processes"), std::string::npos);
  EXPECT_NE(suspended.detail.find("Resume, Kill, Allow once or Always allow"), std::string::npos);
  EXPECT_TRUE(suspended.severe);
  const GovernorToast killed = governor_toast(
      status_with(Json::array({governor_notification_json(1, 1000, 300, "bigjob.exe", "kill")}))
          .notifications[0]);
  EXPECT_EQ(killed.title, "MyClean ended bigjob.exe");
  EXPECT_TRUE(killed.severe);
}

TEST(GovernorToastsTest, FirstStatusOnlySetsTheBaseline) {
  GovernorToasts toasts;
  EXPECT_TRUE(toasts
                  .take(status_with(Json::array(
                      {governor_notification_json(1, 1000, 300, "bigjob.exe", "suspend")})))
                  .empty());
  const std::vector<GovernorToast> next = toasts.take(
      status_with(Json::array({governor_notification_json(1, 1000, 300, "bigjob.exe", "suspend"),
                               governor_notification_json(2, 1010, 400, "other.exe", "suspend")})));
  ASSERT_EQ(next.size(), 1U);
  EXPECT_EQ(next[0].title, "MyClean suspended other.exe");
}

// Observed on the reference machine: a test run under CPU pressure, each test a tree of its own,
// raised 88 toasts in 4 minutes. Spec scenario "A slowed tree raises no toast".
TEST(GovernorToastsTest, ASlowedOrCappedTreeIsNeverToasted) {
  GovernorToasts toasts;
  static_cast<void>(toasts.take(status_with(Json::array())));
  std::int64_t id = 0;
  for (const std::string_view step : {"priority", "ecoqos", "cap_job"}) {
    for (int tree = 0; tree < 30; ++tree) {
      ++id;
      const Json notification = governor_notification_json(
          id, 1000 + (id * 600), static_cast<std::uint32_t>(300 + id), "unit_tests.exe", step);
      EXPECT_TRUE(toasts.take(status_with(Json::array({notification}))).empty()) << step;
    }
  }
}

TEST(GovernorToastsTest, ASuspendIsAlwaysShown) {
  GovernorToasts toasts;
  static_cast<void>(toasts.take(status_with(Json::array())));
  EXPECT_EQ(toasts
                .take(status_with(Json::array(
                    {governor_notification_json(1, 1000, 300, "bigjob.exe", "cap_job")})))
                .size(),
            0U);
  const std::vector<GovernorToast> suspended = toasts.take(status_with(
      Json::array({governor_notification_json(2, 1010, 300, "bigjob.exe", "suspend")})));
  ASSERT_EQ(suspended.size(), 1U);
  EXPECT_TRUE(suspended[0].severe);
}

TEST(GovernorToastsTest, SeenNotificationsAreNotShownAgainAndARestartedServiceIsNoticed) {
  GovernorToasts toasts;
  static_cast<void>(toasts.take(status_with(Json::array())));
  const Json first = Json::array({governor_notification_json(7, 1000, 300, "bigjob.exe", "kill")});
  EXPECT_EQ(toasts.take(status_with(first)).size(), 1U);
  EXPECT_TRUE(toasts.take(status_with(first)).empty());
  // The service restarted: its ids start at 1 again, its times are later.
  EXPECT_EQ(toasts
                .take(status_with(Json::array(
                    {governor_notification_json(1, 2000, 500, "other.exe", "suspend")})))
                .size(),
            1U);
}

// Governor spec, "Orphaned Polling Loops": the proposals and rules of governor.status.
Json orphans_json(std::int64_t proposal_id, std::int64_t time) {
  return Json{{"enabled", true},
              {"min_trees", 3},
              {"min_age_minutes", 10},
              {"proposals", Json::array({Json{{"id", proposal_id},
                                              {"time", time},
                                              {"pattern", "bash /c/x/watch_channel.sh #"},
                                              {"image", "bash.exe"},
                                              {"trees", 88},
                                              {"processes", 176}}})},
              {"rules", Json::array({Json{{"id", 4},
                                          {"pattern", "python collab.py"},
                                          {"image", "python.exe"},
                                          {"rule", "always"},
                                          {"time", 900}}})}};
}

TEST(GovernorStatusTest, ReadsTheOrphanedLoops) {
  Json reply = governor_status_json();
  reply["orphans"] = orphans_json(2, 1000);
  const Result<GovernorStatus> status = parse_governor_status(reply);
  ASSERT_TRUE(status.has_value()) << status.error().message;
  ASSERT_EQ(status->orphan_proposals.size(), 1U);
  EXPECT_EQ(status->orphan_proposals[0].id, 2);
  EXPECT_EQ(status->orphan_proposals[0].pattern, "bash /c/x/watch_channel.sh #");
  EXPECT_EQ(status->orphan_proposals[0].trees, 88);
  EXPECT_EQ(status->orphan_proposals[0].processes, 176);
  ASSERT_EQ(status->orphan_rules.size(), 1U);
  EXPECT_EQ(status->orphan_rules[0].rule, "always");
  EXPECT_EQ(status->orphan_rules[0].time, from_unix_seconds(900));
  EXPECT_EQ(governor_orphans_params(2, "end_now"), (Json{{"id", 2}, {"decision", "end_now"}}));
  EXPECT_TRUE(status_with(Json::array()).orphan_proposals.empty())
      << "a reply without orphans has none";
}

TEST(GovernorToastsTest, ANewProposalIsToastedOnceInActModeOnly) {
  GovernorToasts toasts;
  const auto status = [](std::int64_t id, std::string_view mode) {
    Json reply = governor_status_json();
    reply["mode"] = mode;
    reply["orphans"] = orphans_json(id, 1000 + id);
    return parse_governor_status(reply).value();
  };
  EXPECT_TRUE(toasts.take(status(1, "act")).empty()) << "baseline";
  const std::vector<GovernorToast> shown = toasts.take(status(2, "act"));
  ASSERT_EQ(shown.size(), 1U);
  EXPECT_EQ(shown[0].title, "End 88 loops of bash /c/x/watch_channel.sh #?");
  EXPECT_NE(shown[0].detail.find("End now, Always end this pattern or Ignore"), std::string::npos);
  EXPECT_TRUE(toasts.take(status(2, "act")).empty());
  EXPECT_TRUE(toasts.take(status(3, "observe")).empty());
}

}  // namespace
}  // namespace myclean::tray_model
