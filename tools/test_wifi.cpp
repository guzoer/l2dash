// g++ -std=gnu++17 tools/test_wifi.cpp -o /tmp/test_wifi && /tmp/test_wifi
#include <assert.h>
#include "../src/wifi_list.h"
int main() {
  WifiList w;
  assert(!w.add("", "x") && w.add("a", "1") && w.add("b", "2") && w.add("a", "3") && w.n == 2 && !strcmp(w.net[0].pass, "3"));
  assert(w.add("c", "") && w.add("d", "") && !w.add("e", "") && w.n == 4);
  w.remove(0); assert(w.n == 3 && w.find("a") < 0 && w.find("d") == 2);
  puts("OK");
}
