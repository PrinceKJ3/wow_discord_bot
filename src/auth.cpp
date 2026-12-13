#include "auth.h"
#include <cpr/cpr.h>
#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>
static std::string auth_token;

std::string get_Oauth_token() {
  const char *client_id = std::getenv("WOW_API_CLIENT_ID");
  const char *client_secret = std::getenv("WOW_API_CLIENT_SECRET");
  if (!client_id || !*client_id || !client_secret || !*client_secret) {
    std::cerr << "WOW_API_CLIENT_ID and WOW_API_CLIENT_SECRET must be set\n";
    return std::string("ERROR");
  }

  cpr::Response r =
      cpr::Post(cpr::Url{"https://oauth.battle.net/token"},
                cpr::Authentication{client_id, client_secret,
                                    cpr::AuthMode::BASIC},
                cpr::Payload{{"grant_type", "client_credentials"}});

  if (r.error) {
    return std::string("ERROR");
  }
  nlohmann::json data = nlohmann::json::parse(r.text);
  auth_token = data["access_token"];
  return auth_token;
}
