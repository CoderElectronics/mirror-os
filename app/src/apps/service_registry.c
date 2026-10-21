#include <zephyr/logging/log.h>
#include "service_registry.h"

LOG_MODULE_REGISTER(services, LOG_LEVEL_INF);

void services_init(void) {
    STRUCT_SECTION_FOREACH(service_entry, service) {
        int ret = service->init();
        if (ret != 0) {
            LOG_ERR("service %s init err %d", service->name, ret);
        }
    }
}
