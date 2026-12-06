#include "core/simulation.hpp"
#include "httplib.h"
#include <filesystem>
#include <iostream>
#include <mutex>
int main(int argc, char **argv) {
  int port = 8080;
  try {
    if (argc > 1)
      port = std::stoi(argv[1]);
    if (port < 1024 || port > 65535)
      throw std::invalid_argument("port");
  } catch (...) {
    std::cerr << "Port must be 1024–65535\n";
    return 1;
  }
  Simulation simulation;
  std::mutex mutex;
  httplib::Server server;
  server.set_payload_max_length(8192);
  server.new_task_queue = [] { return new httplib::ThreadPool(4); };
  auto handler = [&](const httplib::Request &req, httplib::Response &res) {
    std::lock_guard<std::mutex> guard(mutex);
    res.set_header("Cache-Control", "no-store");
    try {
      json body = json::object();
      if (req.method != "GET") {
        // Reject cross-origin browser mutations; no CORS is enabled.
        auto origin = req.get_header_value("Origin");
        if (!origin.empty() &&
            origin != "http://127.0.0.1:" + std::to_string(port) &&
            origin != "http://localhost:" + std::to_string(port)) {
          res.status = 403;
          res.set_content("{\"error\":\"Origin rejected\"}",
                          "application/json");
          return;
        }
        if (req.get_header_value("Content-Type").find("application/json") != 0)
          throw std::invalid_argument("Content-Type must be application/json");
        body = json::parse(req.body);
        if (!body.is_object())
          throw std::invalid_argument("Expected JSON object");
      }
      auto integer = [&](const char *key) {
        if (!body.contains(key) || !body[key].is_number_integer())
          throw std::invalid_argument(std::string(key) + " must be an integer");
        auto v = body[key].get<long long>();
        if (v < -1000000 || v > 1000000)
          throw std::invalid_argument("Integer out of range");
        return static_cast<int>(v);
      };
      if (req.path == "/api/processes" && req.method == "POST") {
        simulation.create(body.at("name").get<std::string>(), integer("burst"));
        res.status = 201;
      } else if (req.path == "/api/kill")
        simulation.kill(integer("pid"));
      else if (req.path == "/api/tick")
        simulation.tick();
      else if (req.path == "/api/reset")
        simulation.reset();
      else if (req.path == "/api/config")
        simulation.configure(body.at("algorithm").get<std::string>(),
                             integer("quantum"));
      else if (req.path == "/api/demo")
        simulation.demo();
      res.set_content(simulation.state().dump(), "application/json");
    } catch (const json::exception &e) {
      res.status = 400;
      res.set_content(
          json({{"error", "Invalid JSON or missing/wrongly typed field"}})
              .dump(),
          "application/json");
    } catch (const std::out_of_range &e) {
      res.status = 404;
      res.set_content(json({{"error", e.what()}}).dump(), "application/json");
    } catch (const std::invalid_argument &e) {
      res.status = 400;
      res.set_content(json({{"error", e.what()}}).dump(), "application/json");
    } catch (const std::logic_error &e) {
      res.status = 409;
      res.set_content(json({{"error", e.what()}}).dump(), "application/json");
    }
  };
  server.Get("/api/state", handler);
  for (auto path : {"/api/processes", "/api/kill", "/api/tick", "/api/reset",
                    "/api/config", "/api/demo"})
    server.Post(path, handler);
  std::filesystem::path assets = argc > 2 ? argv[2] : "frontend";
  if (!std::filesystem::exists(assets / "index.html"))
    assets = std::filesystem::absolute(argv[0]).parent_path() / "frontend";
  if (!server.set_mount_point("/", assets.string())) {
    std::cerr << "Cannot find frontend. Run from project root or pass asset "
                 "directory as second argument.\n";
    return 1;
  }
  std::cout << "OScope: http://127.0.0.1:" << port
            << "\nPress Ctrl+C to stop.\n"
            << std::flush;
  if (!server.listen("127.0.0.1", port)) {
    std::cerr << "Cannot bind local port " << port << "\n";
    return 1;
  }
}
