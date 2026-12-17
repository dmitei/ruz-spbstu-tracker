#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace common {

  struct GroupItem {
    int64_t id = 0;
    std::string name;
    int level = 0;
    std::string type;
    int kind = 0;
    std::string spec;
    int year = 0;
  };

  struct FacultyInfo {
    int64_t id = 0;
    std::string name;
    std::string abbr;
  };

  struct FacultyGroupEntry {
    FacultyInfo faculty;
    std::vector<GroupItem> groups;
  };

  struct TeacherItem {
    int64_t id = 0;
    int64_t oid = 0;
    std::string full_name;
    std::string chair;
    std::string grade;
  };

  struct TeachersResponse {
    std::vector<TeacherItem> teachers;
  };

  void to_json(nlohmann::json& j, const GroupItem& g);
  void from_json(const nlohmann::json& j, GroupItem& g);

  void to_json(nlohmann::json& j, const FacultyInfo& f);
  void from_json(const nlohmann::json& j, FacultyInfo& f);

  void to_json(nlohmann::json& j, const FacultyGroupEntry& e);
  void from_json(const nlohmann::json& j, FacultyGroupEntry& e);

  void to_json(nlohmann::json& j, const TeacherItem& t);
  void from_json(const nlohmann::json& j, TeacherItem& t);

  void to_json(nlohmann::json& j, const TeachersResponse& r);
  void from_json(const nlohmann::json& j, TeachersResponse& r);

}