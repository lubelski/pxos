// The simulator's Wi-Fi worker (src/net/wifi_worker.h): no task; the main
// loop runs the waiting job between frames.

#include <Arduino.h>

#include "net/wifi_worker.h"

void startWifiWorker(net::WifiService&) { Serial.printf("ui: wifi worker started=1 core=sim stack=0\n"); }

void pollWifiWorker(net::WifiService& wifi) { wifi.work(); }
