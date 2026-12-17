#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace common {

  struct FavoriteObject {
    int64_t id = 0;
    std::string name;
  };

  struct FavoriteItem {
    int64_t id = 0;
    std::string type; // "group" или "teacher"
    FavoriteObject object;
  };

  struct FavoritesResponse {
    std::vector<FavoriteItem> favorites;
  };

  struct AddFavoriteRequest {
    std::string type;
    int64_t object_id = 0;
  };

  void to_json(nlohmann::json& j, const FavoriteObject& obj);
  void from_json(const nlohmann::json& j, FavoriteObject& obj);

  void to_json(nlohmann::json& j, const FavoriteItem& item);
  void from_json(const nlohmann::json& j, FavoriteItem& item);

  void to_json(nlohmann::json& j, const FavoritesResponse& res);
  void from_json(const nlohmann::json& j, FavoritesResponse& res);

  void to_json(nlohmann::json& j, const AddFavoriteRequest& req);
  void from_json(const nlohmann::json& j, AddFavoriteRequest& req);

}