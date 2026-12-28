#pragma once
#include <nlohmann/json.hpp>
#include <chrono>
#include <optional>
#include <string>

namespace gt {
inline double monotonicSeconds(){
 return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct WoodDrop {
 std::string character;
 int amount;
 double received;
};
// DRF sends signed inventory deltas indexed by the decimal GW2 item id.
inline std::optional<WoodDrop> parseDrop(const std::string& message,double received){
 try {
  auto j=nlohmann::json::parse(message,nullptr,false);
  if(!j.is_object()||!j.contains("kind")||j.at("kind")!="data")return {};
  const auto& p=j.at("payload");
  const auto& items=p.at("drop").at("items");
  if(!items.contains("19722"))return {};
  const auto& n=items.at("19722");
  const auto& name=p.at("character");
  if(!name.is_string()||name.get_ref<const std::string&>().empty()||
     !n.is_number_integer()||n<=0||n>250)return {};
  return WoodDrop{name.get<std::string>(),n.get<int>(),received};
 }catch(const nlohmann::json::exception&){return {};}
}
}
