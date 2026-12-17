#include <common/directory_dto.hpp>

namespace common {

  void to_json(nlohmann::json& j, const GroupItem& g) {
    j = nlohmann::json{
        {"id", g.id}, {"name", g.name}, {"level", g.level},
        {"type", g.type}, {"kind", g.kind}, {"spec", g.spec}, {"year", g.year}};
  }
  void from_json(const nlohmann::json& j, GroupItem& g) {
    j.at("id").get_to(g.id);
    j.at("name").get_to(g.name);
    g.level = j.value("level", 0);
    g.type = j.value("type", "");
    g.kind = j.value("kind", 0);
    g.spec = j.value("spec", "");
    g.year = j.value("year", 0);
  }

  void to_json(nlohmann::json& j, const FacultyInfo& f) {
    j = nlohmann::json{{"id", f.id}, {"name", f.name}, {"abbr", f.abbr}};
  }
  void from_json(const nlohmann::json& j, FacultyInfo& f) {
    j.at("id").get_to(f.id);
    j.at("name").get_to(f.name);
    j.at("abbr").get_to(f.abbr);
  }

  void to_json(nlohmann::json& j, const FacultyGroupEntry& e) {
    j = nlohmann::json{{"faculty", e.faculty}, {"groups", e.groups}};
  }
  void from_json(const nlohmann::json& j, FacultyGroupEntry& e) {
    j.at("faculty").get_to(e.faculty);
    j.at("groups").get_to(e.groups);
  }

  void to_json(nlohmann::json& j, const TeacherItem& t) {
    j = nlohmann::json{
        {"id", t.id}, {"oid", t.oid}, {"full_name", t.full_name},
        {"chair", t.chair}, {"grade", t.grade}};
  }
  void from_json(const nlohmann::json& j, TeacherItem& t) {
    j.at("id").get_to(t.id);
    t.oid = j.value("oid", 0);
    j.at("full_name").get_to(t.full_name);
    t.chair = j.value("chair", "");
    t.grade = j.value("grade", "");
  }

  void to_json(nlohmann::json& j, const TeachersResponse& r) {
    j = nlohmann::json{{"teachers", r.teachers}};
  }
  void from_json(const nlohmann::json& j, TeachersResponse& r) {
    j.at("teachers").get_to(r.teachers);
  }

}