#pragma once

#include "http_client.h"

class AppManager;
namespace lan_install {
bool sync();
void stop();
const char *address();
const char *pin();
bool queued();
bool resume_window_open();
bool run(AppManager *manager, ManifestApp &app, InstallProgress notify, void *context,
         bool &cancelled, const char *&error);
}
