#include "tracker.hpp"

#include <gtest/gtest.h>

namespace {

using server::Json;

Json lesson(const Json& id, const char* name, const char* location) {
    return {{"id", id}, {"name", name}, {"location", location},
            {"start_time", "2026-09-07T10:00:00+03:00"},
            {"groups", {{{"id", 1}}}}};
}

TEST(TrackerDates, ParsesCalendarDatesAndFindsWeekStart) {
    EXPECT_EQ(server::format_date(server::monday_of(server::parse_date("2026-09-13"))),
              "2026-09-07");
    EXPECT_THROW(server::parse_date("2026-02-29"), server::ApiError);
    EXPECT_THROW(server::parse_date("2026-2-01"), server::ApiError);
}

TEST(ScheduleComparison, ReportsModifiedRemovedAndAddedLessons) {
    const auto old_lesson = lesson(1, "Математика", "101");
    const auto new_lesson = lesson(1, "Математика", "102");
    const auto removed = lesson(2, "Химия", "101");
    const auto added = lesson(3, "Физика", "103");
    const auto changes = server::compare_schedules(Json::array({old_lesson, removed}),
                                                     Json::array({added, new_lesson}));
    ASSERT_EQ(changes.size(), 3U);
    EXPECT_EQ(changes[0], (Json{{"change_type", "modified"}, {"old_data", old_lesson},
                                {"new_data", new_lesson}}));
    EXPECT_EQ(changes[1].at("change_type"), "removed");
    EXPECT_EQ(changes[2].at("change_type"), "added");
}

TEST(ScheduleComparison, MatchesLessonsWithoutIdsAndKeepsDuplicates) {
    const auto first = lesson(nullptr, "Алгебра", "201");
    const auto second = lesson(nullptr, "Алгебра", "202");
    EXPECT_TRUE(server::compare_schedules(Json::array({first, second}),
                                           Json::array({second, first})).empty());

    const auto changes = server::compare_schedules(Json::array({first, second, first}),
                                                     Json::array({second, first}));
    ASSERT_EQ(changes.size(), 1U);
    EXPECT_EQ(changes[0].at("change_type"), "removed");
    EXPECT_EQ(changes[0].at("old_data"), first);
}

}
