#include "cluster.h"
#include <dpp/dpp.h>
#include <string>
class discord_bot {
private:
  std::string token;

public:
  dpp::cluster bot;
  discord_bot(std::string auth_token);
  int start();
};
