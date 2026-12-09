#pragma once
#include <cstdint>
struct PendingLayout;
class AppManager;
// Persist the committed installation's event before clearing its request.
bool market_stage_install_receipt(const PendingLayout &install, AppManager *committed_manager);
// Retry one durable receipt after a successful market fetch; no bearer in URLs.
void market_retry_install_receipt();
