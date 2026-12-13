#include "auth.h"
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
static std::string auth_token;

std::string get_Oauth_token() {
  cpr::Response r =
      cpr::Post(cpr::Url{"https://oauth.battle.net/token"},
                cpr::Authentication{WOW_API_CLIENT_ID, WOW_API_SECRET,
                                    cpr::AuthMode::BASIC},
                cpr::Payload{{"grant_type", "client_credentials"}});

  if (r.error) {
    return std::string("ERROR");
  }
  nlohmann::json data = nlohmann::json::parse(r.text);
  auth_token = data["access_token"];
  return auth_token;
}
