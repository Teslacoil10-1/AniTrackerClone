#include "crow.h"
#include "crow/http_response.h"
#include "crow/json.h"
#include "crow/middlewares/cors.h"
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/document/view-fwd.hpp>
#include <bsoncxx/json.hpp>
#include <bsoncxx/types-fwd.hpp>
#include <cstdlib>
#include <format>
#include <iostream>
#include <mongocxx/client.hpp>
#include <mongocxx/exception/exception-fwd.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/pool.hpp>
#include <mongocxx/uri.hpp>
#include <string>
#include <vector>

#define DEBUG_MODE

namespace CONFIG {
constexpr int PORT = 8080;
constexpr const char *DB_NAME = "aniTracker";
constexpr const char *COLLECTION_NAME = "animes";
} // namespace CONFIG

namespace HTTP_RESPONCES {
constexpr int SUCCESS = 200;
constexpr int CREATED = 201;
constexpr int BAD_REQUEST = 400;
constexpr int NOT_FOUND = 404;
constexpr int CONFLICT = 409;
constexpr int SERVER_ERROR = 500;
} // namespace HTTP_RESPONCES

mongocxx::instance &get_mongo_instance() {
  static mongocxx::instance instance{};
  return instance;
}

int main() {
  const char *uri_str = std::getenv("MONGO_URI");
  if (!uri_str) {
    std::cerr << "failed to load env" << '\n';
    return EXIT_FAILURE;
  }

  get_mongo_instance();
  mongocxx::pool pool{mongocxx::uri{uri_str}};

  crow::App<crow::CORSHandler> app;
  auto &cors = app.get_middleware<crow::CORSHandler>();
  cors.global()
      .headers("Content-Type", "Authorization")
      .methods("POST"_method, "GET"_method, "DELETE"_method)
      .origin("http://localhost:5173");

  CROW_ROUTE(app, "/health")([]() {
    crow::json::wvalue health;
    health["running"] = true;
    health["happy"] = false;
    health["message"] = "thats pretty good";

    return health;
  });

  CROW_ROUTE(app, "/add")
      .methods(crow::HTTPMethod::POST)([&pool](const crow::request &req) {
        using bsoncxx::builder::basic::kvp;
        using bsoncxx::builder::basic::make_document;

        auto body = crow::json::load(req.body);
        if (!body || !body.has("name") || !body.has("id") ||
            !body.has("imageUri")) {
          crow::json::wvalue err;
          err["error"] = "Invalid json request";
          return crow::response(HTTP_RESPONCES::BAD_REQUEST, err);
        }

        struct DbPayload {
          std::string name;
          std::string id;
          std::string image_uri;

          bsoncxx::document::value to_bson() const {
            return make_document(kvp("name", name), kvp("id", id),
                                 kvp("image_uri", image_uri));
          }
        };

        DbPayload payload{body["name"].s(), body["id"].s(),
                          body["imageUri"].s()};

        try {
          auto client = pool.acquire();
          auto coll = (*client)[CONFIG::DB_NAME][CONFIG::COLLECTION_NAME];

          if (coll.find_one(make_document(kvp("id", payload.id)))) {
            crow::json::wvalue err;
            err["error"] = "Anime already exists";
            return crow::response(HTTP_RESPONCES::CONFLICT, err);
          }

          auto new_anime = payload.to_bson();
#ifdef DEBUG_MODE
          if (auto res = coll.insert_one(new_anime.view())) {
            std::cout << std::format(
                "inserted ID {}\n",
                res->inserted_id().get_oid().value.to_string());
          }
#else
          coll.insert_one(new_anime.view());
#endif
        } catch (const mongocxx::exception &error) {
          std::cerr << std::format("mongo db erra: {}\n", error.what());
          crow::json::wvalue err;
          err["error"] = "Database error";
          return crow::response(HTTP_RESPONCES::SERVER_ERROR, err);
        }

        crow::json::wvalue res;
        res["message"] = std::format("added {}", payload.name);
        res["id"] = payload.id;
        return crow::response(HTTP_RESPONCES::CREATED, res);
      });

  CROW_ROUTE(app, "/fetch")([&pool](const crow::request &req) {
    using bsoncxx::builder::basic::document;
    using bsoncxx::builder::basic::kvp;
    using bsoncxx::types::b_regex;

    const char *id_param = req.url_params.get("id");
    const char *name_param = req.url_params.get("name");

    document filter{};
    if (id_param) {
      filter.append(kvp("id", id_param));
    } else if (name_param) {
      filter.append(kvp("name", b_regex{name_param, "i"}));
    }

    try {
      auto client = pool.acquire();
      auto coll = (*client)[CONFIG::DB_NAME][CONFIG::COLLECTION_NAME];

      std::vector<crow::json::wvalue> reses;
      for (const bsoncxx::document::view &doc : coll.find(filter.view())) {
        crow::json::wvalue item;

        item["name"] = std::string(doc["name"].get_string().value);
        item["id"] = std::string(doc["id"].get_string().value);
        item["imageUri"] = std::string(doc["image_uri"].get_string().value);
        reses.emplace_back(std::move(item));
      }

      crow::json::wvalue res;
      res["animes"] = std::move(reses);

      return crow::response(HTTP_RESPONCES::SUCCESS, res);

    } catch (const mongocxx::exception &error) {
      std::cerr << std::format("uh oh big error: {}", error.what()) << '\n';
      crow::json::wvalue err;
      err["error"] = "Database error";
      return crow::response(HTTP_RESPONCES::SERVER_ERROR, err);
    }
  });

  CROW_ROUTE(app, "/delete/<string>")
      .methods(crow::HTTPMethod::DELETE)([&pool](const std::string &id) {
        using bsoncxx::builder::basic::kvp;
        using bsoncxx::builder::basic::make_document;

        try {
          auto client = pool.acquire();
          auto coll = (*client)[CONFIG::DB_NAME][CONFIG::COLLECTION_NAME];
          auto res = coll.delete_one(make_document(kvp("id", id)));

          if (!res || res->deleted_count() == 0) {
            crow::json::wvalue err;
            err["error"] = "Anime not found";
            return crow::response(HTTP_RESPONCES::NOT_FOUND, err);
          }

          crow::json::wvalue ok;
          ok["deleted"] = true;
          ok["id"] = id;
          return crow::response(HTTP_RESPONCES::SUCCESS, ok);
        } catch (const mongocxx::exception &error) {
          std::cerr << std::format("delete error: {}\n", error.what());
          crow::json::wvalue err;
          err["error"] = "Database error";
          return crow::response(HTTP_RESPONCES::SERVER_ERROR, err);
        }
      });

  app.port(CONFIG::PORT).multithreaded().run();
  return EXIT_SUCCESS;
}