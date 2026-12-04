#pragma once
#include "Arduino.h"
#include <functional>
#include <map>
#define HTTP_GET 0
#define HTTP_POST 1
class WebServer {
 public:
  std::map<std::string, std::function<void()>> routes;
  std::map<std::string, String> args;
  int code = 0;
  String body;
  explicit WebServer(int) {}
  void on(const char *path, int method, std::function<void()> fn) {
    routes[std::to_string(method) + path] = fn;
  }
  void onNotFound(std::function<void()>) {}
  bool hasArg(const char *name) { return args.count(name) > 0; }
  String arg(const char *name) { return args[name]; }
  void sendHeader(const char *, const char *) {}
  void send(int status, const char *, const String &text) { code = status; body = text; }
  void send_P(int status, const char *type, const char *text) { send(status, type, String(text)); }
  void begin() {}
  void handleClient() {}
};
