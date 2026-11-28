#include "crow.h"
#include "crow/http_response.h"
#include "crow/json.h"
#include "crow/middlewares/cors.h"
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/document/view-fwd.hpp>
#include <bsoncxx/json.hpp>
#include <bsoncxx/types-fwd.hpp>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <iostream>
#include <mongocxx/client.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/pool.hpp>
#include <mongocxx/uri.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace CONFIG {
constexpr int DEFAULT_PORT = 8080;
constexpr const char *DB_NAME = "aniTracker";
constexpr const char *COLLECTION_NAME = "animes";
constexpr size_t MAX_NAME_LEN = 200;
constexpr size_t MAX_ID_LEN = 64;
constexpr size_t MAX_URI_LEN = 2048;
} // namespace CONFIG

namespace HTTP_RESPONSES {
constexpr int SUCCESS = 200;
constexpr int CREATED = 201;
constexpr int BAD_REQUEST = 400;
constexpr int UNAUTHORIZED = 401;
constexpr int NOT_FOUND = 404;
constexpr int CONFLICT = 409;
constexpr int SERVER_ERROR = 500;
} // namespace HTTP_RESPONSES

namespace {
bool constant_time_eq(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  volatile unsigned char diff = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    diff |= static_cast<unsigned char>(a[i] ^ b[i]);
  }
  return diff == 0;
}

std::string escape_regex(std::string_view input) {
  static constexpr std::string_view meta = R"(\.^$|()[]{}*+?)";
  std::string out;
  out.reserve(input.size() * 2);
  for (char c : input) {
    if (meta.find(c) != std::string_view::npos) out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

bool is_valid_http_url(std::string_view uri) {
  return !uri.empty() && uri.size() <= CONFIG::MAX_URI_LEN &&
         (uri.starts_with("https://") || uri.starts_with("http://"));
}
} // namespace

struct SecurityHeaders {
  struct context {};
  void before_handle(crow::request &, crow::response &, context &) {}
  void after_handle(crow::request &, crow::response &res, context &) {
    res.add_header("X-Content-Type-Options", "nosniff");
    res.add_header("X-Frame-Options", "DENY");
    res.add_header("Referrer-Policy", "no-referrer");
    res.add_header("Strict-Transport-Security",
                   "max-age=63072000; includeSubDomains; preload");
    res.add_header("Permissions-Policy",
                   "geolocation=(), microphone=(), camera=()");
  }
};

struct AdminAuth {
  struct context {};
  std::string expected_header;

  void before_handle(crow::request &req, crow::response &res, context &) {
    if (req.method == crow::HTTPMethod::OPTIONS ||
        req.method == crow::HTTPMethod::GET) {
      return;
    }

    const std::string &auth = req.get_header_value("Authorization");
    if (!constant_time_eq(auth, expected_header)) {
      res.code = HTTP_RESPONSES::UNAUTHORIZED;
      res.set_header("Content-Type", "application/json");
      res.body = R"({"error":"Unauthorized"})";
      res.end();
    }
  }
  void after_handle(crow::request &, crow::response &, context &) {}
};

mongocxx::instance &get_mongo_instance() {
  static mongocxx::instance instance{};
  return instance;
}

int main() {
  const char *uri_str = std::getenv("MONGO_URI");
  const char *api_secret = std::getenv("API_SECRET");
  const char *allowed_origin = std::getenv("ALLOWED_ORIGIN");
  const char *port_str = std::getenv("PORT");

  if (!uri_str || !api_secret || !allowed_origin) {
    std::cerr << "Missing required env vars: MONGO_URI, API_SECRET, ALLOWED_ORIGIN\n";
    return EXIT_FAILURE;
  }

  int port = port_str ? std::atoi(port_str) : CONFIG::DEFAULT_PORT;

  get_mongo_instance();
  mongocxx::pool pool{mongocxx::uri{uri_str}};

  crow::App<crow::CORSHandler, SecurityHeaders, AdminAuth> app;
  app.loglevel(crow::LogLevel::Warning);

  app.get_middleware<AdminAuth>().expected_header =
      std::string("Bearer ") + api_secret;

  auto &cors = app.get_middleware<crow::CORSHandler>();
  cors.global()
      .headers("Content-Type", "Authorization")
      .methods("POST"_method, "GET"_method, "DELETE"_method, "OPTIONS"_method)
      .origin(allowed_origin);

  CROW_ROUTE(app, "/health")([]() {
    crow::json::wvalue health;
    health["running"] = true;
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
          err["error"] = "Invalid JSON request";
          return crow::response(HTTP_RESPONSES::BAD_REQUEST, err);
        }

        std::string name = body["name"].s();
        std::string id = body["id"].s();
        std::string image_uri = body["imageUri"].s();

        if (name.empty() || name.size() > CONFIG::MAX_NAME_LEN ||
            id.empty() || id.size() > CONFIG::MAX_ID_LEN ||
            !is_valid_http_url(image_uri)) {
          crow::json::wvalue err;
          err["error"] = "Invalid field lengths or imageUri protocol";
          return crow::response(HTTP_RESPONSES::BAD_REQUEST, err);
        }

        try {
          auto client = pool.acquire();
          auto coll = (*client)[CONFIG::DB_NAME][CONFIG::COLLECTION_NAME];

          if (coll.find_one(make_document(kvp("id", id)))) {
            crow::json::wvalue err;
            err["error"] = "Anime already exists";
            return crow::response(HTTP_RESPONSES::CONFLICT, err);
          }

          auto doc = make_document(kvp("name", name), kvp("id", id),
                                   kvp("image_uri", image_uri));
          coll.insert_one(doc.view());
        } catch (const mongocxx::exception &error) {
          std::cerr << std::format("MongoDB add error: {}\n", error.what());
          crow::json::wvalue err;
          err["error"] = "Database error";
          return crow::response(HTTP_RESPONSES::SERVER_ERROR, err);
        }

        crow::json::wvalue res;
        res["message"] = std::format("added {}", name);
        res["id"] = id;
        return crow::response(HTTP_RESPONSES::CREATED, res);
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
      std::string safe_name = escape_regex(name_param);
      filter.append(kvp("name", b_regex{safe_name, "i"}));
    }

    try {
      auto client = pool.acquire();
      auto coll = (*client)[CONFIG::DB_NAME][CONFIG::COLLECTION_NAME];

      std::vector<crow::json::wvalue> items;
      for (const bsoncxx::document::view &doc : coll.find(filter.view())) {
        crow::json::wvalue item;
        item["name"] = std::string(doc["name"].get_string().value);
        item["id"] = std::string(doc["id"].get_string().value);
        item["imageUri"] = std::string(doc["image_uri"].get_string().value);
        items.emplace_back(std::move(item));
      }

      crow::json::wvalue res;
      res["animes"] = std::move(items);
      return crow::response(HTTP_RESPONSES::SUCCESS, res);
    } catch (const mongocxx::exception &error) {
      std::cerr << std::format("MongoDB fetch error: {}\n", error.what());
      crow::json::wvalue err;
      err["error"] = "Database error";
      return crow::response(HTTP_RESPONSES::SERVER_ERROR, err);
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
            return crow::response(HTTP_RESPONSES::NOT_FOUND, err);
          }

          crow::json::wvalue ok;
          ok["deleted"] = true;
          ok["id"] = id;
          return crow::response(HTTP_RESPONSES::SUCCESS, ok);
        } catch (const mongocxx::exception &error) {
          std::cerr << std::format("MongoDB delete error: {}\n", error.what());
          crow::json::wvalue err;
          err["error"] = "Database error";
          return crow::response(HTTP_RESPONSES::SERVER_ERROR, err);
        }
      });

  app.port(port).multithreaded().run();
  return EXIT_SUCCESS;
}