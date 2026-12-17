#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace common {

  struct BuildingInfo {
    int64_t id = 0;
    std::string name;
  };

  struct AuditoryInfo {
    int64_t id = 0;
    std::string name;
    std::optional<BuildingInfo> building;
  };

  struct LessonTypeObj {
    int id = 0;
    std::string name;
    std::string abbr;
  };

  struct LessonTeacher {
    int64_t id = 0;
    std::string full_name;
  };

  struct LessonGroup {
    int64_t id = 0;
    std::string name;
  };

  struct LessonItem {
    std::string subject;
    std::string subject_short;
    int type = 0;
    std::optional<LessonTypeObj> typeObj;
    std::string additional_info;
    std::string time_start;
    std::string time_end;
    int parity = 0;
    std::vector<LessonGroup> groups;
    std::vector<LessonTeacher> teachers;
    std::vector<AuditoryInfo> auditories;
  };

  struct DaySchedule {
    int weekday = 0;
    std::string date;
    std::vector<LessonItem> lessons;
  };

  struct WeekInfo {
    std::string date_start;
    std::string date_end;
    bool is_odd = false;
  };

  struct TargetRef {
    int64_t id = 0;
    std::string name;
  };

  struct ScheduleResponse {
    WeekInfo week;
    std::vector<DaySchedule> days;
    std::optional<TargetRef> group;
    std::optional<TargetRef> teacher;
  };

  void to_json(nlohmann::json& j, const BuildingInfo& b);
  void from_json(const nlohmann::json& j, BuildingInfo& b);

  void to_json(nlohmann::json& j, const AuditoryInfo& a);
  void from_json(const nlohmann::json& j, AuditoryInfo& a);

  void to_json(nlohmann::json& j, const LessonTypeObj& t);
  void from_json(const nlohmann::json& j, LessonTypeObj& t);

  void to_json(nlohmann::json& j, const LessonTeacher& t);
  void from_json(const nlohmann::json& j, LessonTeacher& t);

  void to_json(nlohmann::json& j, const LessonGroup& g);
  void from_json(const nlohmann::json& j, LessonGroup& g);

  void to_json(nlohmann::json& j, const LessonItem& l);
  void from_json(const nlohmann::json& j, LessonItem& l);

  void to_json(nlohmann::json& j, const DaySchedule& d);
  void from_json(const nlohmann::json& j, DaySchedule& d);

  void to_json(nlohmann::json& j, const WeekInfo& w);
  void from_json(const nlohmann::json& j, WeekInfo& w);

  void to_json(nlohmann::json& j, const TargetRef& t);
  void from_json(const nlohmann::json& j, TargetRef& t);

  void to_json(nlohmann::json& j, const ScheduleResponse& s);
  void from_json(const nlohmann::json& j, ScheduleResponse& s);

}