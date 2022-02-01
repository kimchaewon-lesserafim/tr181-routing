/****************************************************************************
**
** Copyright (c) 2021 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#include <amxc/amxc.h>
#include <amxp/amxp.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_types.h>
#include <amxd/amxd_action.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>

#include <amxm/amxm.h>

#include "common.h"
#include "routing_manager.h"
#include "subscription_manager.h"
#include "dm_interface.h"
#include "netdev_integration.h"
#include "routing_dm_manager.h"
#include "ipvx.h"
#include "routing_route_information_netmodel.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define ROUTING_ROUTER_ACTION_ADD "add-route"
#define ROUTING_ROUTER_ACTION_REMOVE "remove-route"

static routing_manager_t routing_manager;
static routing_manager_app_t app;

static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser);
static const char* routing_get_route_ctrl(amxd_object_t* routing);
static void update_childs_enable_param(amxd_object_t* router_ipvX_forwarding_obj, bool parent_enabled);

static void routing_build_route_data_struct(amxd_object_t* route, amxc_var_t* data, ipvx_t version);
static void routing_build_route_data_struct_ipv4(const amxc_var_t* const src, amxc_var_t* data);
static void routing_build_route_data_struct_ipv6(const amxc_var_t* const src, amxc_var_t* data);

static amxd_status_t routing_manager_call_ctrl(amxd_object_t* route,
                                               const char* action,
                                               bool clean);

rmi_return_code_t routing_manager_init(void) {
    rmi_return_code_t rc = rmi_error;

    subscription_manager_init(&routing_manager.subscription_manager);

    when_false_l((rc = ipv4_routes_init(&routing_manager.ipv4_routes)) == rmi_ok,
                 exit,
                 "IPv4Routes initialization failed");

    when_false_l((rc = ipv6_routes_init(&routing_manager.ipv6_routes)) == rmi_ok,
                 exit,
                 "IPv6Routes initialization failed");

    when_false_l((rc = netdev_subscribe_events(&routing_manager)) == rmi_ok,
                 exit,
                 "Failed to subscribe for NetDev evnets");

    when_false_l((rc = ipv4_routes_initial_route_population(&routing_manager.ipv4_routes)) == rmi_ok,
                 exit,
                 "Unable to populate initial IPv4 forwarding");

    when_false_l((rc = ipv6_routes_initial_route_population(&routing_manager.ipv6_routes)) == rmi_ok,
                 exit,
                 "Unable to populate initial IPv4 forwarding");

exit:
    return rc;
}

void routing_manager_cleanup(void) {
    subscription_manager_cleanup(&routing_manager.subscription_manager);
    ipv4_routes_cleanup(&routing_manager.ipv4_routes);
    ipv6_routes_cleanup(&routing_manager.ipv6_routes);
}

amxd_dm_t* PRIVATE routing_manager_get_dm(void) {
    return app.dm;
}

amxo_parser_t* PRIVATE routing_manager_get_parser(void) {
    return app.parser;
}

amxb_bus_ctx_t* PRIVATE routing_manager_get_context(void) {
    return app.context;
}

const cstring_t routing_manager_get_prefix(void) {
    return amxc_string_get(&app.prefix, 0);
}

cstring_t routing_manager_get_prefix_with_value(const cstring_t value) {
    cstring_t ret = NULL;
    amxc_string_t prefix_with_value;

    amxc_string_init(&prefix_with_value, 0);

    when_str_empty(value, exit);

    amxc_string_setf(&prefix_with_value, "%s%s", routing_manager_get_prefix(), value);
    ret = amxc_string_dup(&prefix_with_value, 0, amxc_string_text_length(&prefix_with_value));
exit:
    amxc_string_clean(&prefix_with_value);
    return ret;
}

int _routing_manager_main(int reason, amxd_dm_t* dm, amxo_parser_t* parser) {
    int retval = 0;
    const cstring_t prefix = NULL;

    switch(reason) {
    case AMXO_START:
        app.dm = dm;
        app.parser = parser;
        app.context = resolve_context(parser);
        amxc_string_init(&app.prefix, 0);

        netdev_integration_init();
        routing_dm_mngr_init();
        if((retval = routing_manager_init()) != 0) {
            routing_manager_cleanup();
        }
        if(routing_route_information_init() != amxd_status_ok) {
            routing_route_information_cleanup();
            retval = -1;
        }

        prefix = GET_CHAR(&parser->config, "prefix_");
        when_null_status(prefix, exit, retval = -1);
        amxc_string_setf(&app.prefix, "%s", prefix);

        break;
    case AMXO_STOP:
        routing_manager_cleanup();
        netdev_integration_cleanup();
        routing_route_information_cleanup();
        app.parser = NULL;
        app.dm = NULL;
        amxc_string_clean(&app.prefix);
        break;
    }
exit:
    return retval;
}

void _route_manager_routing_router_enable_changed(UNUSED const char* const sig_name,
                                                  const amxc_var_t* const data,
                                                  UNUSED void* const priv) {
    amxd_object_t* router_inst = NULL;
    bool enable = false;

    router_inst = amxd_dm_findf(routing_manager_get_dm(), "%s", GETP_CHAR(data, "path"));
    when_null(router_inst, exit);

    enable = amxd_object_get_value(bool, router_inst, "Enable", NULL);
    update_childs_enable_param(amxd_object_get(router_inst, "IPv4Forwarding"), enable);
    update_childs_enable_param(amxd_object_get(router_inst, "IPv6Forwarding"), enable);
    set_status_routing_router(router_inst, (enable == 1 ? ROUTER_STATUS_ENABLED : ROUTER_STATUS_DISABLED));
exit:
    return;
}

static void update_childs_enable_param(amxd_object_t* router_ipvX_forwarding_obj, bool parent_enabled) {
    amxd_object_t* router_ipvX_forwarding_inst = NULL;
    bool instance_enable = false;
    const cstring_t action = NULL;

    amxd_object_iterate(instance, it2, router_ipvX_forwarding_obj) {
        router_ipvX_forwarding_inst = amxc_container_of(it2, amxd_object_t, it);
        instance_enable = amxd_object_get_value(bool, router_ipvX_forwarding_inst, "Enable", NULL);
        if(instance_enable) {
            if(parent_enabled) {
                action = ROUTING_ROUTER_ACTION_ADD;
            } else {
                action = ROUTING_ROUTER_ACTION_REMOVE;
            }

            if(routing_manager_call_ctrl(router_ipvX_forwarding_inst, action, true) != amxd_status_ok) {
                SAH_TRACEZ_ERROR(ME, "Failed to update instance");
            }
        }
    }
}

amxd_status_t _check_is_empty_or_in(amxd_object_t* object,
                                    amxd_param_t* param,
                                    amxd_action_t reason,
                                    const amxc_var_t* const args,
                                    amxc_var_t* const retval,
                                    void* priv) {
    amxd_status_t status = amxd_status_unknown_error;

    status = amxd_action_param_check_is_in(object, param, reason,
                                           args, retval, priv);

    if(status != amxd_status_ok) {
        char* input = amxc_var_dyncast(cstring_t, args);
        if((input == NULL) || (*input == 0)) {
            status = amxd_status_ok;
        }
        free(input);
    }

    return status;
}

void _print_event(UNUSED const char* const sig_name,
                  UNUSED const amxc_var_t* const data,
                  UNUSED void* const priv) {
#ifdef DM_TRACE
    printf("event received - %s\n", sig_name);
    if(data != NULL) {
        printf("Event data = \n");
        fflush(stdout);
        amxc_var_dump(data, STDOUT_FILENO);
    }
#endif
}

static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser) {
    amxo_connection_t* context = NULL;

    amxc_llist_iterate(it, parser->connections) {
        context = amxc_llist_it_get_data(it, amxo_connection_t, it);
        when_not_null(context, exit);
    }

exit:
    return NULL != context ? (amxb_bus_ctx_t*) context->priv : NULL;
}

static const char* routing_get_route_ctrl(amxd_object_t* routing) {
    const amxc_var_t* routeing_ctrl = amxd_object_get_param_value(routing, ROUTING_CTRL);

    return GET_CHAR(routeing_ctrl, NULL);
}

amxd_status_t _route_forwarding_deleted_ipvx_route(amxd_object_t* object,
                                                   amxd_param_t* param,
                                                   amxd_action_t reason,
                                                   const amxc_var_t* const args,
                                                   amxc_var_t* const retval,
                                                   void* priv) {
    amxd_status_t status = amxd_action_object_destroy(object, param, reason, args, retval, priv);
    bool instance_enabled = false;
    router_forwarding_info_t* info = NULL;

    when_failed(status, exit);
    info = (router_forwarding_info_t*) object->priv;
    if((info != NULL) && (info->removed_by_netdev == 1)) {
        goto exit;
    }

    instance_enabled = amxd_object_get_value(bool, object, "Enable", NULL);
    if(instance_enabled) {
        when_failed_trace(routing_manager_call_ctrl(object, ROUTING_ROUTER_ACTION_REMOVE, true), exit, ERROR, "Failed to remove the routing router forwarding instance");
    }

    SAH_TRACEZ_INFO(ME, "Successfully removed the routing router forwarding instance");
exit:
    free(info);
    object->priv = NULL;
    return status;
}


void _route_manager_routing_router_forwarding_enable_changed(UNUSED const char* const sig_name,
                                                             const amxc_var_t* const data,
                                                             UNUSED void* const priv) {
    const char* action = ROUTING_ROUTER_ACTION_REMOVE;
    router_forwarding_info_t* info = NULL;
    amxd_object_t* instance = amxd_dm_signal_get_object(routing_manager_get_dm(), data);
    bool parent_enabled = false;

    when_null_trace(instance, exit, ERROR, "Failed to find the changed instance");
    info = (router_forwarding_info_t*) instance->priv;

    if((info != NULL) && (info->changed_by_netdev == 1)) {
        info->changed_by_netdev = false;
        goto exit;
    }
    parent_enabled = amxd_object_get_value(bool, amxd_object_get_parent(amxd_object_get_parent(instance)), "Enable", NULL);
    when_false(parent_enabled, exit);

    if(true == amxd_object_get_value(bool, instance, "Enable", NULL)) {
        action = ROUTING_ROUTER_ACTION_ADD;
    }

    if(routing_manager_call_ctrl(instance, action, true) != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to update the routing router forwarding instance");
    } else {
        SAH_TRACEZ_INFO(ME, "Successfully updated the routing router forwarding instance");
    }
exit:
    return;
}

void _route_manager_routing_router_forwarding_added(UNUSED const char* const sig_name,
                                                    const amxc_var_t* const data,
                                                    UNUSED void* const priv) {
    router_forwarding_info_t* info = NULL;
    amxd_object_t* obj = amxd_dm_signal_get_object(routing_manager_get_dm(), data);
    amxd_object_t* instance = amxd_object_get_instance(obj, NULL, GET_UINT32(data, "index"));
    bool instance_enabled = false;
    bool parent_enabled = false;

    when_null_trace(instance, exit, ERROR, "Failed to find the added instance");
    info = (router_forwarding_info_t*) instance->priv;

    if((info != NULL) && (info->added_by_netdev == 1)) {
        goto exit;
    }

    instance_enabled = amxd_object_get_value(bool, instance, "Enable", NULL);
    when_false(instance_enabled, exit);
    parent_enabled = amxd_object_get_value(bool, amxd_object_get_parent(obj), "Enable", NULL);
    when_false(parent_enabled, exit);

    if(routing_manager_call_ctrl(instance, ROUTING_ROUTER_ACTION_ADD, false) != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to add the routing router forwarding instance");
    } else {
        SAH_TRACEZ_INFO(ME, "Successfully added the routing router forwarding instance");
    }
exit:
    return;
}

static void routing_build_route_data_struct(amxd_object_t* route, amxc_var_t* data, ipvx_t version) {
    amxc_var_t parameters;

    amxc_var_init(&parameters);
    when_null_l(route, exit, "Route is null");
    when_null(data, exit);

    amxc_var_set_type(data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(uint32_t, data, "IPVx", version);
    amxd_object_get_params(route, &parameters, amxd_dm_access_protected);
    if(IPV4 == version) {
        routing_build_route_data_struct_ipv4(&parameters, data);
    } else {
        routing_build_route_data_struct_ipv6(&parameters, data);
    }

exit:
    amxc_var_clean(&parameters);
}

void set_status_routing_router(amxd_object_t* obj, int status) {
    amxd_trans_t trans;

    amxd_trans_init(&trans);

    amxd_trans_select_object(&trans, obj);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    if(status == ROUTER_STATUS_ENABLED) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "Enabled");
    } else if(status == ROUTER_STATUS_DISABLED) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "Disabled");
    } else if(status == ROUTER_STATUS_ERROR) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "Error");
    } else {
        amxd_trans_set_value(cstring_t, &trans, "Status", "Error");
        SAH_TRACEZ_ERROR(ME, "Invalid status '%d' value is given", status);
    }

    amxd_trans_apply(&trans, routing_manager_get_dm());
    amxd_trans_clean(&trans);
}

static amxd_status_t routing_manager_call_ctrl(amxd_object_t* route,
                                               const char* action,
                                               bool clean) {
    amxd_status_t status = amxd_status_invalid_function;
    amxd_object_t* instance = amxd_dm_findf(routing_manager_get_dm(), "Routing.");
    const char* routing_ctrl = NULL;
    ipvx_t ipvx = IPV4;
    amxc_var_t data;
    cstring_t origin = NULL;
    amxc_var_t ret;
    int exec_succes = -1;
    int new_status = ROUTER_STATUS_ERROR;

    amxc_var_init(&data);
    amxc_var_init(&ret);
    when_null_trace(instance, exit, ERROR, "Cannot find the Routing. object");
    when_null_trace(action, exit, ERROR, "Empty action parameter given");
    when_null_trace(route, exit, ERROR, "Empty route instance given");

    origin = amxd_object_get_value(cstring_t, route, "Origin", NULL);
    when_str_empty_trace(origin, exit, ERROR, "Could not find the param origin");
    if(strcmp(origin, "Automatic") == 0) {
        SAH_TRACEZ_WARNING(ME, "Cannot change IPvXForwarding.%s object with origin(automatic)", route->name);
        status = amxd_status_ok;
        goto exit;
    }

    if(strncmp(amxd_object_get_name(amxd_object_get_parent(route), AMXD_OBJECT_NAMED), "IPv6", strlen("IPv6")) == 0) {
        ipvx = IPV6;
    }

    routing_build_route_data_struct(route, &data, ipvx);
    routing_ctrl = routing_get_route_ctrl(instance);

    if(clean) {
        route_event_manager_remove_object((IPV4 == ipvx ? &routing_manager.ipv4_routes.route_event_manager : &routing_manager.ipv6_routes.route_event_manager), route);
    }

    exec_succes = amxm_execute_function(routing_ctrl, MOD_BRIDGE_CTRL, action, &data, &ret);
    if((exec_succes == 0) && (amxc_var_constcast(int32_t, &ret) != -1)) {
        new_status = (strcmp(ROUTING_ROUTER_ACTION_ADD, action) == 0 ? ROUTER_STATUS_ENABLED : ROUTER_STATUS_DISABLED);
        status = amxd_status_ok;
    }
    set_status_routing_router(route, new_status);
exit:
    free(origin);
    amxc_var_clean(&ret);
    amxc_var_clean(&data);
    return status;
}

static void routing_build_route_data_struct_ipv4(const amxc_var_t* const src, amxc_var_t* data) {
    const cstring_t gateway = NULL;
    const cstring_t dest_ip_address = NULL;
    const cstring_t dest_subnet_mask = NULL;

    when_null(src, exit);
    when_null(data, exit);

    gateway = GETP_CHAR(src, "GatewayIPAddress");
    dest_ip_address = GETP_CHAR(src, "DestIPAddress");
    dest_subnet_mask = GETP_CHAR(src, "DestSubnetMask");

    dest_ip_address = (dest_ip_address == NULL || *dest_ip_address == '\0') ? "0.0.0.0" : dest_ip_address;
    dest_subnet_mask = (dest_subnet_mask == NULL || *dest_subnet_mask == '\0') ? "0.0.0.0" : dest_subnet_mask;
    gateway = (gateway == NULL || *gateway == '\0') ? "0.0.0.0" : gateway;

    amxc_var_add_key(cstring_t, data, "DestIPAddress", dest_ip_address);
    amxc_var_add_key(cstring_t, data, "DestSubnetMask", dest_subnet_mask);
    amxc_var_add_key(cstring_t, data, "GatewayIPAddress", gateway);
    amxc_var_add_key(cstring_t, data, "Interface", GETP_CHAR(src, "Interface"));
    amxc_var_add_key(cstring_t, data, "Alias", GETP_CHAR(src, "Alias"));
exit:
    return;
}

static void routing_build_route_data_struct_ipv6(const amxc_var_t* const src, amxc_var_t* data) {
    when_null(src, exit);
    when_null(data, exit);

    amxc_var_add_key(cstring_t, data, "DestIPPrefix", GETP_CHAR(src, "DestIPPrefix"));
    amxc_var_add_key(cstring_t, data, "Interface", GETP_CHAR(src, "Interface"));
    amxc_var_add_key(cstring_t, data, "Alias", GETP_CHAR(src, "Alias"));
exit:
    return;
}
