#include <common/favorites_dto.hpp>

namespace common {

  void to_json(nlohmann::json& j, const FavoriteObject& obj) {
    j = nlohmann::json{{"id", obj.id}, {"name", obj.name}};
  }

  void from_json(const nlohmann::json& j, FavoriteObject& obj) {
    j.at("id").get_to(obj.id);
    j.at("name").get_to(obj.name);
  }

  void to_json(nlohmann::json& j, const FavoriteItem& item) {
    j = nlohmann::json{{"id", item.id}, {"type", item.type}, {"object", item.object}};
  }

  void from_json(const nlohmann::json& j, FavoriteItem& item) {
    j.at("id").get_to(item.id);
    j.at("type").get_to(item.type);
    j.at("object").get_to(item.object);
  }

  void to_json(nlohmann::json& j, const FavoritesResponse& res) {
    j = nlohmann::json{{"favorites", res.favorites}};
  }

  void from_json(const nlohmann::json& j, FavoritesResponse& res) {
    j.at("favorites").get_to(res.favorites);
  }

  void to_json(nlohmann::json& j, const AddFavoriteRequest& req) {
    j = nlohmann::json{{"type", req.type}, {"object_id", req.object_id}};
  }

  void from_json(const nlohmann::json& j, AddFavoriteRequest& req) {
    j.at("type").get_to(req.type);
    j.at("object_id").get_to(req.object_id);
  }

}