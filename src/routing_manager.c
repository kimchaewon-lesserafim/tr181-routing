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
#include "netdev_interface_name.h"
#include "routing_dm_manager.h"
#include "routing_ipvforwarding_info.h"
#include "routing_ipvforwarding.h"
#include "routing_route_information_netmodel.h"
#include "netmodel/client.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static routing_manager_t routing_manager;
static routing_manager_app_t app;

static amxc_var_t* get_config(void);
static void load_fw_module(void);
static void unload_fw_module(void);
static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser);
static const char* routing_get_route_ctrl(amxd_object_t* routing);

static void routing_build_route_data_struct(amxd_object_t* route, amxc_var_t* data, ipvx_t version);
static void routing_build_route_data_struct_ipv4(amxd_object_t* const route, amxc_var_t* data);
static void routing_build_route_data_struct_ipv6(amxd_object_t* const route, amxc_var_t* data);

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

static amxc_var_t* get_config(void) {
    amxc_var_t* config = NULL;
    if(app.parser != NULL) {
        config = &(app.parser->config);
    }
    return config;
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

static void load_fw_module(void) {
    amxc_string_t mod_path;
    int ret = -1;
    amxd_object_t* router_obj = NULL;
    const char* module = NULL;
    const char* dir = GETP_CHAR(get_config(), "modules.fw-directory");

    amxc_string_init(&mod_path, 0);

    when_str_empty_trace(dir, exit, ERROR, "Could not find the fw module path");
    router_obj = amxd_dm_findf(routing_manager_get_dm(), "Routing.");
    when_null_trace(router_obj, exit, ERROR, "Failed to get the router object");
    module = amxc_var_constcast(cstring_t, amxd_object_get_param_value(router_obj, "FWController"));
    when_str_empty_trace(module, exit, ERROR, "Could not find the fw module name");

    amxc_string_setf(&mod_path, "%s/%s.so", dir, module);
    ret = amxm_so_open(&app.so, "fw", amxc_string_get(&mod_path, 0));
    if(ret != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to load module[%s]", amxc_string_get(&mod_path, 0));
    }
exit:
    amxc_string_clean(&mod_path);
}

static void unload_fw_module(void) {
    app.so = NULL;
    amxm_close_all();
}

int _routing_manager_main(int reason, amxd_dm_t* dm, amxo_parser_t* parser) {
    int retval = -1;
    const cstring_t prefix = NULL;

    switch(reason) {
    case AMXO_START:
        app.dm = dm;
        app.parser = parser;
        app.context = resolve_context(parser);
        amxc_string_init(&app.prefix, 0);

        when_false_trace(netmodel_initialize() == 1, exit, ERROR, "Failed to init netmodel");
        load_fw_module();

        netdev_interface_name_init();
        routing_dm_mngr_init();
        if(routing_manager_init() != 0) {
            routing_manager_cleanup();
        }
        routing_route_information_init();
        prefix = GET_CHAR(&parser->config, "prefix_");
        when_null(prefix, exit);
        amxc_string_setf(&app.prefix, "%s", prefix);
        routing_ipvforwarding_init();

        break;
    case AMXO_STOP:
        routing_manager_cleanup();
        routing_route_information_cleanup();
        routing_ipvforwarding_cleanup();
        netdev_interface_name_cleanup();

        app.parser = NULL;
        app.dm = NULL;
        amxc_string_clean(&app.prefix);

        unload_fw_module();
        netmodel_cleanup();
        break;
    }
    retval = 0;
exit:
    return retval;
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

static void routing_build_route_data_struct(amxd_object_t* route, amxc_var_t* data, ipvx_t version) {
    when_null_l(route, exit, "Route is null");
    when_null(data, exit);

    amxc_var_set_type(data, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(uint32_t, data, "IPVx", version);
    if(IPV4 == version) {
        routing_build_route_data_struct_ipv4(route, data);
    } else {
        routing_build_route_data_struct_ipv6(route, data);
    }

exit:
    return;
}

amxd_status_t routing_manager_call_ctrl(amxd_object_t* route,
                                        const char* action) {
    amxd_status_t status = amxd_status_invalid_function;
    amxd_object_t* instance = amxd_dm_findf(routing_manager_get_dm(), "Routing.");
    const char* routing_ctrl = NULL;
    amxc_var_t data;
    amxc_var_t ret;
    int exec_succes = -1;
    ipvx_t ipvx = IPV4;

    amxc_var_init(&data);
    amxc_var_init(&ret);
    when_null_trace(instance, exit, ERROR, "Cannot find the Routing. object");
    when_null_trace(action, exit, ERROR, "Empty action parameter given");
    when_null_trace(route, exit, ERROR, "Empty route instance given");

    if(strncmp(amxd_object_get_name(amxd_object_get_parent(route), AMXD_OBJECT_NAMED), "IPv6", strlen("IPv6")) == 0) {
        ipvx = IPV6;
    }
    routing_build_route_data_struct(route, &data, ipvx);
    routing_ctrl = routing_get_route_ctrl(instance);

    if(strcmp(action, ROUTING_ROUTER_ACTION_REMOVE) == 0) {
        route_event_manager_remove_object((IPV4 == ipvx ? &routing_manager.ipv4_routes.route_event_manager : &routing_manager.ipv6_routes.route_event_manager), route);
    }

    exec_succes = amxm_execute_function(routing_ctrl, MOD_BRIDGE_CTRL, action, &data, &ret);
    if((exec_succes == 0) && (amxc_var_constcast(int32_t, &ret) != -1)) {
        status = amxd_status_ok;
    }
exit:
    amxc_var_clean(&ret);
    amxc_var_clean(&data);
    return status;
}

amxd_status_t _route_forwarding_deleted_ipvx_route(amxd_object_t* object,
                                                   amxd_param_t* param,
                                                   amxd_action_t reason,
                                                   const amxc_var_t* const args,
                                                   amxc_var_t* const retval,
                                                   void* priv) {
    amxd_status_t status = amxd_action_object_destroy(object, param, reason, args, retval, priv);
    route_forwarding_info_t* info = NULL;

    when_failed(status, exit);
    when_null(object, exit);
    info = (route_forwarding_info_t*) object->priv;
    when_null(info, exit);
    if(info->removed_by_netdev == 1) {
        netdev_unsubscribe_get_ip_path(object);
        goto exit;
    }
    when_null(info->intf_name, exit);

    route_event_manager_remove_object((&routing_manager.ipv4_routes.route_event_manager), object);
    routing_ipvforwarding_disable_query(object);
exit:
    if(info != NULL) {
        route_forwarding_info_clear(object);
    }
    return status;
}

static void routing_build_route_data_struct_ipv4(amxd_object_t* const route, amxc_var_t* data) {
    route_forwarding_info_t* route_forwarding_info = NULL;
    amxc_var_t parameters;

    amxc_var_init(&parameters);

    when_null(data, exit);
    when_null(route, exit);
    route_forwarding_info = (route_forwarding_info_t*) route->priv;
    when_null_trace(route_forwarding_info, exit, ERROR, "Could not find the intf name");

    amxd_object_get_params(route, &parameters, amxd_dm_access_protected);

    amxc_var_add_key(cstring_t, data, "DestIPAddress", GETP_CHAR(&parameters, "DestIPAddress"));
    amxc_var_add_key(cstring_t, data, "DestSubnetMask", GETP_CHAR(&parameters, "DestSubnetMask"));
    amxc_var_add_key(cstring_t, data, "Alias", GETP_CHAR(&parameters, "Alias"));
    amxc_var_add_key(cstring_t, data, "GatewayIPAddress", route_forwarding_info->last_set_gateway);
    amxc_var_add_key(cstring_t, data, "Interface", route_forwarding_info->intf_name);
exit:
    amxc_var_clean(&parameters);
    return;
}

static void routing_build_route_data_struct_ipv6(amxd_object_t* const route, amxc_var_t* data) {
    amxc_var_t parameters;
    route_forwarding_info_t* route_forwarding_info = NULL;

    amxc_var_init(&parameters);

    when_null(data, exit);
    when_null(route, exit);
    route_forwarding_info = (route_forwarding_info_t*) route->priv;
    when_null_trace(route_forwarding_info, exit, ERROR, "Could not find the intf name");

    amxd_object_get_params(route, &parameters, amxd_dm_access_protected);

    amxc_var_add_key(cstring_t, data, "DestIPPrefix", GETP_CHAR(&parameters, "DestIPPrefix"));
    amxc_var_add_key(cstring_t, data, "Type", GETP_CHAR(&parameters, "Type"));
    amxc_var_add_key(cstring_t, data, "Alias", GETP_CHAR(&parameters, "Alias"));
    amxc_var_add_key(cstring_t, data, "NextHop", GETP_CHAR(&parameters, "NextHop"));
    amxc_var_add_key(cstring_t, data, "Interface", route_forwarding_info->intf_name);
exit:
    amxc_var_clean(&parameters);
    return;
}
