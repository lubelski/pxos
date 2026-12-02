// Where Preferences > Wi-Fi's radio work runs (wifi_service.h,
// WifiService::work). On the device, wifi_worker_esp32.cpp starts a FreeRTOS
// task of its own on core 0, so a scan's or a join's seconds never hold up
// the main loop's taps and refreshes; pollWifiWorker() does nothing there.
// The simulator links sim/wifi_worker.cpp: no task, and pollWifiWorker()
// runs the waiting job in the main loop. Its radio model reports how long
// the work would take, and the service shows it for that long on the
// simulator's clock.
#pragma once

#include "wifi_service.h"

void startWifiWorker(net::WifiService& wifi);
void pollWifiWorker(net::WifiService& wifi);
