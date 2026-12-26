// Where a web fetch runs (web_service.h, WebService::work). On the device,
// web_worker_esp32.cpp starts a FreeRTOS task for each fetch, which ends
// when the fetch does, so its stack is held only while a fetch runs and
// the main loop's taps and refreshes go on meanwhile; pollWebWorker() does
// nothing there. The simulator links sim/web_worker.cpp: no task, and
// pollWebWorker() runs the waiting fetch in the main loop, its models
// moving the simulator's clock.
#pragma once

#include "web_service.h"

// After WebService::start(): runs the fetch. False on the device when the
// task could not be made (no memory for its stack): the caller then drops
// the fetch (WebService::drop).
bool startWebWorker(net::WebService& web);
void pollWebWorker(net::WebService& web);
