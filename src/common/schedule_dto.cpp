#include <common/schedule_dto.hpp>

namespace common {

  void to_json(nlohmann::json& j, const BuildingInfo& b) {
    j = nlohmann::json{{"id", b.id}, {"name", b.name}};
  }
  void from_json(const nlohmann::json& j, BuildingInfo& b) {
    j.at("id").get_to(b.id);
    j.at("name").get_to(b.name);
  }

  void to_json(nlohmann::json& j, const AuditoryInfo& a) {
    j = nlohmann::json{{"id", a.id}, {"name", a.name}};
    if (a.building.has_value()) {
      j["building"] = *a.building;
    }
  }
  void from_json(const nlohmann::json& j, AuditoryInfo& a) {
    j.at("id").get_to(a.id);
    j.at("name").get_to(a.name);
    if (j.contains("building") && !j["building"].is_null()) {
      a.building = j["building"].get<BuildingInfo>();
    }
  }

  void to_json(nlohmann::json& j, const LessonTypeObj& t) {
    j = nlohmann::json{{"id", t.id}, {"name", t.name}, {"abbr", t.abbr}};
  }
  void from_json(const nlohmann::json& j, LessonTypeObj& t) {
    j.at("id").get_to(t.id);
    j.at("name").get_to(t.name);
    j.at("abbr").get_to(t.abbr);
  }

  void to_json(nlohmann::json& j, const LessonTeacher& t) {
    j = nlohmann::json{{"id", t.id}, {"full_name", t.full_name}};
  }
  void from_json(const nlohmann::json& j, LessonTeacher& t) {
    j.at("id").get_to(t.id);
    j.at("full_name").get_to(t.full_name);
  }

  void to_json(nlohmann::json& j, const LessonGroup& g) {
    j = nlohmann::json{{"id", g.id}, {"name", g.name}};
  }
  void from_json(const nlohmann::json& j, LessonGroup& g) {
    j.at("id").get_to(g.id);
    j.at("name").get_to(g.name);
  }

  void to_json(nlohmann::json& j, const LessonItem& l) {
    j = nlohmann::json{
        {"subject", l.subject},
        {"subject_short", l.subject_short},
        {"type", l.type},
        {"additional_info", l.additional_info},
        {"time_start", l.time_start},
        {"time_end", l.time_end},
        {"parity", l.parity},
        {"groups", l.groups},
        {"teachers", l.teachers},
        {"auditories", l.auditories}};
    if (l.typeObj.has_value()) {
      j["typeObj"] = *l.typeObj;
    }
  }
  void from_json(const nlohmann::json& j, LessonItem& l) {
    j.at("subject").get_to(l.subject);
    l.subject_short = j.value("subject_short", "");
    l.type = j.value("type", 0);
    l.additional_info = j.value("additional_info", "");
    j.at("time_start").get_to(l.time_start);
    j.at("time_end").get_to(l.time_end);
    l.parity = j.value("parity", 0);

    if (j.contains("groups") && j["groups"].is_array()) {
      j["groups"].get_to(l.groups);
    }
    if (j.contains("teachers") && j["teachers"].is_array()) {
      j["teachers"].get_to(l.teachers);
    }
    if (j.contains("auditories") && j["auditories"].is_array()) {
      j["auditories"].get_to(l.auditories);
    }
    if (j.contains("typeObj") && !j["typeObj"].is_null()) {
      l.typeObj = j["typeObj"].get<LessonTypeObj>();
    }
  }

  void to_json(nlohmann::json& j, const DaySchedule& d) {
    j = nlohmann::json{{"weekday", d.weekday}, {"date", d.date}, {"lessons", d.lessons}};
  }
  void from_json(const nlohmann::json& j, DaySchedule& d) {
    j.at("weekday").get_to(d.weekday);
    j.at("date").get_to(d.date);
    j.at("lessons").get_to(d.lessons);
  }

  void to_json(nlohmann::json& j, const WeekInfo& w) {
    j = nlohmann::json{{"date_start", w.date_start}, {"date_end", w.date_end}, {"is_odd", w.is_odd}};
  }
  void from_json(const nlohmann::json& j, WeekInfo& w) {
    j.at("date_start").get_to(w.date_start);
    j.at("date_end").get_to(w.date_end);
    j.at("is_odd").get_to(w.is_odd);
  }

  void to_json(nlohmann::json& j, const TargetRef& t) {
    j = nlohmann::json{{"id", t.id}, {"name", t.name}};
  }
  void from_json(const nlohmann::json& j, TargetRef& t) {
    j.at("id").get_to(t.id);
    if (j.contains("name")) {
      j.at("name").get_to(t.name);
    } else if (j.contains("full_name")) {
      j.at("full_name").get_to(t.name);
    }
  }

  void to_json(nlohmann::json& j, const ScheduleResponse& s) {
    j = nlohmann::json{{"week", s.week}, {"days", s.days}};
    if (s.group.has_value()) j["group"] = *s.group;
    if (s.teacher.has_value()) j["teacher"] = *s.teacher;
  }
  void from_json(const nlohmann::json& j, ScheduleResponse& s) {
    j.at("week").get_to(s.week);
    j.at("days").get_to(s.days);
    if (j.contains("group") && !j["group"].is_null()) {
      s.group = j["group"].get<TargetRef>();
    }
    if (j.contains("teacher") && !j["teacher"].is_null()) {
      s.teacher = j["teacher"].get<TargetRef>();
    }
  }

}