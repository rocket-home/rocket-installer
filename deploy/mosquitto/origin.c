// A bridged publication is indistinguishable from a device report to MQTT clients.
// Copy only direct reports into a broker-private namespace (# excludes $ topics).
#include <mosquitto.h>
#include <mosquitto_broker.h>
#include <mosquitto_plugin.h>
#include <string.h>
#include <stdio.h>

static bool trusted(struct mosquitto *client, const char *name)
{
    const char *user = mosquitto_client_username(client);
    const char *id = mosquitto_client_id(client);
    return user && id && !strcmp(user, name) && !strcmp(id, name);
}

// A wildcard subscription on the LAN must never reveal private registers,
// programs or unpublished state. The installer uses password authentication for other LAN traffic.
static int acl(int event, void *data, void *userdata)
{
    struct mosquitto_evt_acl_check *msg = data;
    if (msg->access != MOSQ_ACL_READ || !msg->topic) return MOSQ_ERR_SUCCESS;
    if (strncmp(msg->topic, "rocket/hub/v1/", 14) && strncmp(msg->topic, "$RH/", 4))
        return MOSQ_ERR_SUCCESS;
    if (trusted(msg->client, "rocket-executor")) return MOSQ_ERR_SUCCESS;
    if (!strcmp(msg->topic, "rocket/hub/v1/up") && trusted(msg->client, "rocket-cloud"))
        return MOSQ_ERR_SUCCESS;
    return MOSQ_ERR_ACL_DENIED;
}

static int observe(int event, void *data, void *userdata)
{
    struct mosquitto_evt_message *msg = data;
    if (!msg->client) return MOSQ_ERR_SUCCESS;
    const char *id = mosquitto_client_id(msg->client);
    const char *t = msg->topic;
    if (!id || !t) return MOSQ_ERR_SUCCESS;
    bool bridge = trusted(msg->client, "rocket-cloud");
    bool runner = trusted(msg->client, "rocket-executor");
    if (!strncmp(t, "$RH/", 4) ||
        (!strcmp(t, "rocket/hub/v1/down") && !bridge) ||
        (!strcmp(t, "rocket/hub/v1/up") && !runner))
        return MOSQ_ERR_ACL_DENIED;
    if (bridge || runner || msg->payloadlen > 262144) return MOSQ_ERR_SUCCESS;

    bool coordinator = !strcmp(t, "zigbee2mqtt/bridge/devices");
    if (!coordinator && strncmp(t, "generic/", 8) && strncmp(t, "amethyst/", 9)
        && strncmp(t, "milafire/", 9)) return MOSQ_ERR_SUCCESS;
    char topic[512];
    if (snprintf(topic, sizeof topic, "$RH/direct/%s", t) >= (int)sizeof topic)
        return MOSQ_ERR_SUCCESS;
    // Do not copy device telemetry. The address alone is sufficient for non-Zigbee devices.
    mosquitto_broker_publish_copy(NULL, topic, coordinator ? msg->payloadlen : 1,
        coordinator ? msg->payload : "1", 0, false, NULL);
    return MOSQ_ERR_SUCCESS;
}

int mosquitto_plugin_version(int count, const int *versions)
{
    for (int i = 0; i < count; i++) if (versions[i] == 5) return 5;
    return -1;
}

int mosquitto_plugin_init(mosquitto_plugin_id_t *id, void **user, struct mosquitto_opt *opts, int count)
{
    int rc = mosquitto_callback_register(id, MOSQ_EVT_ACL_CHECK, acl, NULL, NULL);
    if (rc != MOSQ_ERR_SUCCESS) return rc;
    return mosquitto_callback_register(id, MOSQ_EVT_MESSAGE, observe, NULL, NULL);
}

int mosquitto_plugin_cleanup(void *user, struct mosquitto_opt *opts, int count)
{
    return MOSQ_ERR_SUCCESS;
}
