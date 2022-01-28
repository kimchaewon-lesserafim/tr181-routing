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

static routing_manager_t routing_manager;
static routing_manager_app_t app;

static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser);
static const char* routing_get_route_ctrl(amxd_object_t* routing);
static void routing_build_route_data_struct(amxd_object_t* route, amxc_var_t* data, ipvx_t version);

static void routing_build_route_data_struct_ipv4(const amxc_var_t* const src, amxc_var_t* data);
static void routing_build_route_data_struct_ipv6(const amxc_var_t* const src, amxc_var_t* data);

static amxd_status_t _routing_manager_add_ipvx_route(amxd_object_t* object,
                                                     amxd_param_t* param,
                                                     amxd_action_t reason,
                                                     const amxc_var_t* const args,
                                                     amxc_var_t* const retval,
                                                     void* priv,
                                                     ipvx_t ipvx);

static amxd_status_t _routing_manager_remove_ipvx_route(amxd_object_t* object,
                                                        amxd_param_t* param,
                                                        amxd_action_t reason,
                                                        const amxc_var_t* const args,
                                                        amxc_var_t* const retval,
                                                        void* priv,
                                                        ipvx_t ipvx);

static amxd_status_t _routing_manager_update_ipvx_route(amxd_object_t* object,
                                                        amxd_param_t* param,
                                                        amxd_action_t reason,
                                                        const amxc_var_t* const args,
                                                        amxc_var_t* const retval,
                                                        void* priv,
                                                        ipvx_t ipvx);

static amxd_status_t routing_manager_call_ctrl(amxd_object_t* object_tmpl,
                                               amxd_object_t* route,
                                               const char* action,
                                               int index,
                                               ipvx_t ipvx,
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

amxd_status_t _routing_manager_add_ipv4_route(amxd_object_t* object,
                                              amxd_param_t* param,
                                              amxd_action_t reason,
                                              const amxc_var_t* const args,
                                              amxc_var_t* const retval,
                                              void* priv) {
    return _routing_manager_add_ipvx_route(object, param, reason, args, retval, priv, IPV4);
}


amxd_status_t _routing_manager_add_ipv6_route(amxd_object_t* object,
                                              amxd_param_t* param,
                                              amxd_action_t reason,
                                              const amxc_var_t* const args,
                                              amxc_var_t* const retval,
                                              void* priv) {
    return _routing_manager_add_ipvx_route(object, param, reason, args, retval, priv, IPV6);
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

amxd_status_t _routing_manager_remove_ipv4_route(amxd_object_t* object,
                                                 amxd_param_t* param,
                                                 amxd_action_t reason,
                                                 const amxc_var_t* const args,
                                                 amxc_var_t* const retval,
                                                 void* priv) {
    return _routing_manager_remove_ipvx_route(object, param, reason, args, retval, priv, IPV4);
}


amxd_status_t _routing_manager_remove_ipv6_route(amxd_object_t* object,
                                                 amxd_param_t* param,
                                                 amxd_action_t reason,
                                                 const amxc_var_t* const args,
                                                 amxc_var_t* const retval,
                                                 void* priv) {
    return _routing_manager_remove_ipvx_route(object, param, reason, args, retval, priv, IPV6);
}


amxd_status_t _routing_manager_update_ipv4_route(amxd_object_t* object,
                                                 amxd_param_t* param,
                                                 amxd_action_t reason,
                                                 const amxc_var_t* const args,
                                                 amxc_var_t* const retval,
                                                 void* priv) {
    return _routing_manager_update_ipvx_route(object, param, reason, args, retval, priv, IPV4);
}


amxd_status_t _routing_manager_update_ipv6_route(amxd_object_t* object,
                                                 amxd_param_t* param,
                                                 amxd_action_t reason,
                                                 const amxc_var_t* const args,
                                                 amxc_var_t* const retval,
                                                 void* priv) {
    return _routing_manager_update_ipvx_route(object, param, reason, args, retval, priv, IPV6);
}

void routing_manager_enable_cb(bool enable) {
    amxd_object_t* ipv4 = amxd_dm_findf(routing_manager_get_dm(), "Routing.Router.IPv4Forwarding");
    amxd_object_t* ipv6 = amxd_dm_findf(routing_manager_get_dm(), "Routing.Router.IPv6Forwarding");

    if(NULL != ipv4) {
        amxd_object_enable_action_cb(ipv4, action_object_add_inst, _routing_manager_add_ipv4_route, enable);
        amxd_object_enable_action_cb(ipv4, action_object_del_inst, _routing_manager_remove_ipv4_route, enable);
        amxd_object_enable_action_cb(ipv4, action_object_write, _routing_manager_update_ipv4_route, enable);
    }

    if(NULL != ipv6) {
        amxd_object_enable_action_cb(ipv6, action_object_add_inst, _routing_manager_add_ipv6_route, enable);
        amxd_object_enable_action_cb(ipv6, action_object_del_inst, _routing_manager_remove_ipv6_route, enable);
        amxd_object_enable_action_cb(ipv4, action_object_write, _routing_manager_update_ipv6_route, enable);
    }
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

static amxd_status_t _routing_manager_add_ipvx_route(amxd_object_t* object,
                                                     amxd_param_t* param,
                                                     amxd_action_t reason,
                                                     const amxc_var_t* const args,
                                                     amxc_var_t* const retval,
                                                     void* priv,
                                                     ipvx_t ipvx) {
    amxd_status_t status = amxd_status_unknown_error;
    int index = -1;
    bool enabled = false;

    status = amxd_action_object_add_inst(object, param, reason, args, retval, priv);
    index = GET_UINT32(retval, "index");

    when_failed_l(status, exit, "Failed to add obj instance %d", status);

    enabled = amxd_object_get_value(bool, object, "Enable", NULL);
    if(enabled) {
        status = routing_manager_call_ctrl(object, NULL, "add-route", index, ipvx, false);
    }

exit:
    return status;
}

static amxd_status_t _routing_manager_remove_ipvx_route(amxd_object_t* object,
                                                        amxd_param_t* param,
                                                        amxd_action_t reason,
                                                        const amxc_var_t* const args,
                                                        amxc_var_t* const retval,
                                                        void* priv,
                                                        ipvx_t ipvx) {
    amxd_status_t status = amxd_status_unknown_error;
    int index = -1;
    bool enabled = false;

    status = amxd_action_object_del_inst(object, param, reason, args, retval, priv);
    index = GET_UINT32(args, "index");
    when_failed_l(status, exit, "Failed to remove obj instance %d", status);

    enabled = amxd_object_get_value(bool, object, "Enable", NULL);
    if(enabled) {
        route_event_manager_remove_object((IPV4 == ipvx ?
                                           &routing_manager.ipv4_routes.route_event_manager :
                                           &routing_manager.ipv6_routes.route_event_manager), object);
        status = routing_manager_call_ctrl(object, NULL, "remove-route", index, ipvx, true);
    }

exit:
    return status;
}

static amxd_status_t _routing_manager_update_ipvx_route(amxd_object_t* object,
                                                        amxd_param_t* param,
                                                        amxd_action_t reason,
                                                        const amxc_var_t* const args,
                                                        amxc_var_t* const retval,
                                                        void* priv,
                                                        ipvx_t ipvx) {
    amxd_status_t status = amxd_status_unknown_error;
    int index = -1;
    bool enabled = false;
    bool propagate = false;
    amxc_var_t* parameters = NULL;
    when_null(object, exit);
    status = amxd_action_object_write(object, param, reason, args, retval, priv);
    when_failed(status, exit);
    index = amxd_object_get_index(object);
    parameters = amxc_var_get_path(args, "parameters.Enable", AMXC_VAR_FLAG_DEFAULT);
    propagate = NULL != parameters;
    SAH_TRACEZ_INFO(ME, "Update object with index %d [propagate =  %d]", index, propagate);

    if(propagate) {
        enabled = amxd_object_get_value(bool, object, "Enable", NULL);
        if(enabled) {
            status = routing_manager_call_ctrl(NULL, object, "add-route", index, ipvx, true);
        } else {
            status = routing_manager_call_ctrl(NULL, object, "remove-route", index, ipvx, true);
        }
    }
exit:
    return status;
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

static amxd_status_t routing_manager_call_ctrl(amxd_object_t* object_tmpl,
                                               amxd_object_t* route,
                                               const char* action,
                                               int index,
                                               ipvx_t ipvx,
                                               bool clean) {
    amxd_status_t status = amxd_status_unknown_error;
    amxd_object_t* instance = amxd_dm_findf(routing_manager_get_dm(), "Routing.");
    const char* routing_ctrl = NULL;
    amxc_var_t data;
    amxc_var_t ret;

    amxc_var_init(&data);
    amxc_var_init(&ret);
    when_null(instance, exit);

    if(NULL == route) {
        when_null(object_tmpl, exit);
        route = amxd_object_get_instance(object_tmpl, NULL, index);
    }

    routing_build_route_data_struct(route, &data, ipvx);
    routing_ctrl = routing_get_route_ctrl(instance);

    if(clean) {
        route_event_manager_remove_object((IPV4 == ipvx ? &routing_manager.ipv4_routes.route_event_manager :
                                           &routing_manager.ipv6_routes.route_event_manager), route);
    }

    if(amxm_execute_function(routing_ctrl, MOD_BRIDGE_CTRL, action, &data, &ret) != 0) {
        status = amxd_status_invalid_function;
        SAH_TRACEZ_ERROR(ME, "Cannot execute ctrl %s function %s", routing_ctrl, action);
    }

exit:
    amxc_var_clean(&ret);
    amxc_var_clean(&data);
    return status;
}

static void routing_build_route_data_struct_ipv4(const amxc_var_t* const src, amxc_var_t* data) {
    when_null(src, exit);
    when_null(data, exit);

    amxc_var_add_key(cstring_t, data, "DestIPAddress", GETP_CHAR(src, "DestIPAddress"));
    amxc_var_add_key(cstring_t, data, "DestSubnetMask", GETP_CHAR(src, "DestSubnetMask"));
    amxc_var_add_key(cstring_t, data, "GatewayIPAddress", GETP_CHAR(src, "GatewayIPAddress"));
    amxc_var_add_key(cstring_t, data, "Interface", GETP_CHAR(src, "Interface"));
    amxc_var_add_key(cstring_t, data, "Alias", GETP_CHAR(src, "Alias"));

exit:
    return;
}

static void routing_build_route_data_struct_ipv6(const amxc_var_t* const src, amxc_var_t* data) {
    when_null(src, exit);
    when_null(data, exit);
    amxc_var_add_key(cstring_t, data, "IPv6Prefix", GETP_CHAR(src, "IPv6Prefix"));
    amxc_var_add_key(cstring_t, data, "Interface", GETP_CHAR(src, "Interface"));
    amxc_var_add_key(cstring_t, data, "Alias", GETP_CHAR(src, "Alias"));

exit:
    return;
}
