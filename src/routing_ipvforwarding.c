/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2021 SoftAtHome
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

#include "routing_ipvforwarding.h"
#include "routing_ipvforwarding_info.h"
#include "netmodel/client.h"
#include "routing_manager.h"

#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>
#include <amxd/amxd_action.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <arpa/inet.h>

/**********************************************************
* Type definitions
**********************************************************/

#define IPV4FORWARDING_ORIGIN_DHCPV4 "DHCPv4"
#define IPV4FORWARDING_ORIGIN_IPCP "IPCP"
#define IPV4FORWARDING_ORIGIN_RIP "RIP"

#define IPV6FORWARDING_ORIGIN_DHCPV6 "DHCPv6"
#define IPV6FORWARDING_ORIGIN_RA "RA"
#define IPV6FORWARDING_ORIGIN_RIPNG "RIPng"

#define IPVFORWARDING_ORIGIN_OSPF "OSPF"
#define IPVFORWARDING_ORIGIN_STATIC "Static"
#define IPVFORWARDING_ORIGIN_AUTOMATIC "Automatic"

/**********************************************************
* Variable declarations
**********************************************************/

/**********************************************************
* Function Prototypes
**********************************************************/
static amxd_status_t routing_ipvforwarding_update_routing_table(amxd_object_t* obj, const cstring_t default_route_gateway);
static void routing_ipvforwarding_handle_origins(route_forwarding_info_t* route_forwarding_info, const cstring_t origin);
static void routing_ipvforwarding_enable_query(amxd_object_t* obj);
static void update_is_static_route_param(amxd_object_t* instance);
static void update_childs_enable_param(amxd_object_t* router_ipvX_forwarding_obj, bool parent_enabled);
static void routing_ipvforwarding_dhcp_ip_changed_cb(const char* const sig_name,
                                                     const amxc_var_t* const data,
                                                     void* const priv);
static void routing_ipvforwarding_intf_changed_cb(const char* const sig_name,
                                                  const amxc_var_t* const data,
                                                  void* const priv);
static void routing_ipvforwarding_ppp_intf_changed_cb(UNUSED const char* const sig_name,
                                                      const amxc_var_t* const data,
                                                      void* const priv);
static void routing_ipvforwarding_ppp_ip_changed_cb(UNUSED const char* const sig_name,
                                                    const amxc_var_t* const data,
                                                    void* const priv);
static amxd_status_t routing_ipvforwarding_set_gw(amxd_object_t* obj, const cstring_t default_route_gateway);
static amxd_status_t routing_ipvforwarding_enable_gw(amxd_object_t* obj, bool enable);

/**********************************************************
* Functions
**********************************************************/

void routing_ipvforwarding_disable_query(amxd_object_t* obj) {
    amxd_status_t status = amxd_status_unknown_error;
    cstring_t origin = amxd_object_get_value(cstring_t, obj, "Origin", NULL);
    route_forwarding_info_t* route_forwarding_info = NULL;

    when_null_trace(obj, exit, ERROR, "No object given");
    route_forwarding_info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(route_forwarding_info, exit, ERROR, "No route_forwarding_info_t found in the object");
    when_null_trace(origin, exit, ERROR, "No origin parameter found");

    if(strcmp(origin, IPVFORWARDING_ORIGIN_AUTOMATIC) == 0) {
        routing_ipvforwarding_set_status(obj, ROUTER_STATUS_ERROR);
        SAH_TRACEZ_INFO(ME, "Cannot change IPvXForwarding object with the origin value 'Automatic'");
        goto exit;
    }

    if(strcmp(origin, IPV4FORWARDING_ORIGIN_DHCPV4) == 0) {
        status = routing_ipvforwarding_set_gw(obj, NULL);
    } else if(strcmp(origin, IPV4FORWARDING_ORIGIN_IPCP) == 0) {
        status = routing_ipvforwarding_set_gw(obj, NULL);
    } else {
        status = routing_ipvforwarding_enable_gw(obj, false);
    }
    when_failed_trace(status, exit, ERROR, "Failed to disable instance");
    SAH_TRACEZ_INFO(ME, "Successfully disabled an ipforwarding query");
exit:
    route_forwarding_info_clear_content((route_forwarding_info_t*) obj->priv);
    free(origin);
    return;
}

static void routing_ipvforwarding_enable_query(amxd_object_t* obj) {
    bool instance_enabled = false;
    bool parent_enabled = false;
    cstring_t origin = NULL;
    route_forwarding_info_t* route_forwarding_info = NULL;

    when_null_trace(obj, exit, ERROR, "no object found");
    route_forwarding_info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(route_forwarding_info->obj, exit, ERROR, "Not able to find the default route info object");
    when_false_trace(route_forwarding_info->intf_path == NULL, exit, ERROR, "intf path should be empty");
    when_false_trace(route_forwarding_info->intf_query == NULL, exit, ERROR, "intf query should be empty");
    when_false_trace(route_forwarding_info->ip_query == NULL, exit, ERROR, "dhcp query should be empty");

    instance_enabled = amxd_object_get_value(bool, obj, "Enable", NULL);
    parent_enabled = amxd_object_get_value(bool, amxd_object_get_parent(amxd_object_get_parent(obj)), "Enable", NULL);
    if((parent_enabled == false) || (instance_enabled == false)) {
        goto exit;
    }

    origin = amxd_object_get_value(cstring_t, route_forwarding_info->obj, "Origin", NULL);
    when_null_trace(origin, exit, ERROR, "Could not get the origin parameter");
    if(strcmp(origin, IPVFORWARDING_ORIGIN_AUTOMATIC) == 0) {
        routing_ipvforwarding_set_status(route_forwarding_info->obj, ROUTER_STATUS_ENABLED);
        SAH_TRACEZ_INFO(ME, "Cannot change IPvXForwarding object with the origin value '%s'", IPVFORWARDING_ORIGIN_AUTOMATIC);
        goto exit;
    }

    route_forwarding_info->intf_path = amxd_object_get_value(cstring_t, route_forwarding_info->obj, "Interface", NULL);
    when_null_trace(route_forwarding_info->intf_path, exit, ERROR, "the Interface parameter could not be found");
    update_is_static_route_param(obj);

    routing_ipvforwarding_handle_origins(route_forwarding_info, origin);
exit:
    free(origin);
    return;
}

static void routing_ipvforwarding_handle_origins(route_forwarding_info_t* route_forwarding_info, const cstring_t origin) {
    bool success = false;
    if(strcmp(origin, IPV4FORWARDING_ORIGIN_DHCPV4) == 0) {
        route_forwarding_info->ip_query = netmodel_openQuery_getFirstParameter(route_forwarding_info->intf_path, "routing-manager", "IPRouters", "ipv4-up", netmodel_traverse_down, routing_ipvforwarding_dhcp_ip_changed_cb, (void*) route_forwarding_info);
        success = (route_forwarding_info->ip_query != NULL);
    } else if(strcmp(origin, IPV4FORWARDING_ORIGIN_IPCP) == 0) {
        route_forwarding_info->intf_query = netmodel_openQuery_getFirstParameter(route_forwarding_info->intf_path, "routing-manager", "NetDevName", "netdev-up && ppp", netmodel_traverse_down, routing_ipvforwarding_ppp_intf_changed_cb, (void*) route_forwarding_info);
        success = (route_forwarding_info->intf_query != NULL);
    } else {
        if(*(route_forwarding_info->intf_path) == 0) {//it is possible to add a route without an intf_path
            amxc_var_t var;
            amxc_var_init(&var);
            routing_ipvforwarding_intf_changed_cb(NULL, &var, (void*) route_forwarding_info);
            amxc_var_clean(&var);
            success = true;
        } else {
            route_forwarding_info->intf_query = netmodel_openQuery_getFirstParameter(route_forwarding_info->intf_path, "routing-manager", "NetDevName", "netdev-up", netmodel_traverse_down, routing_ipvforwarding_intf_changed_cb, (void*) route_forwarding_info);
            success = (route_forwarding_info->intf_query != NULL);
        }
    }

    if(!success) {
        SAH_TRACEZ_ERROR(ME, "Failed to add a query to netmodel, make sure the interface param has a valid value");
        routing_ipvforwarding_set_status(route_forwarding_info->obj, ROUTER_STATUS_ERROR);
        free(route_forwarding_info->intf_path);
        route_forwarding_info->intf_path = NULL;
        free(route_forwarding_info->intf_name);
        route_forwarding_info->intf_name = NULL;
    } else {
        SAH_TRACEZ_INFO(ME, "Successfully added a dhcp query to netmodel, for the default route intf %s", route_forwarding_info->intf_path);
    }
}

static void routing_ipvforwarding_intf_changed_cb(UNUSED const char* const sig_name,
                                                  const amxc_var_t* const data,
                                                  void* const priv) {
    route_forwarding_info_t* route_forwarding_info = (route_forwarding_info_t*) priv;
    cstring_t intf_name = NULL;
    bool no_intf_param_was_given = false;

    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(data, exit, ERROR, "Invalid data parameter");
    when_null_trace(route_forwarding_info->intf_path, exit, ERROR, "the Interface parameter should not be NULL");

    intf_name = amxc_var_dyncast(cstring_t, data);

    no_intf_param_was_given = (route_forwarding_info->intf_path[0] == '\0');//when no intf_path is given we are still able to add an ip route
    if(!no_intf_param_was_given && ((intf_name == NULL) || (intf_name[0] == '\0'))) {
        routing_ipvforwarding_enable_gw(route_forwarding_info->obj, false);
        routing_ipvforwarding_set_status(route_forwarding_info->obj, ROUTER_STATUS_ERROR);

        free(route_forwarding_info->intf_name);
        route_forwarding_info->intf_name = NULL;
        free(intf_name);
    } else {
        free(route_forwarding_info->intf_name);
        route_forwarding_info->intf_name = intf_name;

        routing_ipvforwarding_enable_gw(route_forwarding_info->obj, true);
    }
exit:
    return;
}

static cstring_t get_first_string_in_var(const amxc_var_t* const data) {
    cstring_t first_string = NULL;
    amxc_var_t string_list_var;

    amxc_var_init(&string_list_var);

    when_null_trace(data, exit, ERROR, "Bad input parameter to split the string");

    amxc_var_convert(&string_list_var, data, AMXC_VAR_ID_CSV_STRING);
    amxc_var_cast(&string_list_var, AMXC_VAR_ID_LIST);
    first_string = amxc_var_dyncast(cstring_t, amxc_var_get_first(&string_list_var));
exit:
    amxc_var_clean(&string_list_var);
    return first_string;
}

static void routing_ipvforwarding_dhcp_ip_changed_cb(UNUSED const char* const sig_name,
                                                     const amxc_var_t* const data,
                                                     void* const priv) {
    route_forwarding_info_t* route_forwarding_info = (route_forwarding_info_t*) priv;
    cstring_t default_route_gateway = NULL;

    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(data, exit, ERROR, "Invalid data parameter");
    when_null_trace(route_forwarding_info->obj, exit, ERROR, "Not able to find the default route info object");

    default_route_gateway = get_first_string_in_var(data);
    (void) routing_ipvforwarding_set_gw(route_forwarding_info->obj, default_route_gateway);
    free(default_route_gateway);
exit:
    return;
}

static void routing_ipvforwarding_ppp_intf_changed_cb(UNUSED const char* const sig_name,
                                                      const amxc_var_t* const data,
                                                      void* const priv) {
    route_forwarding_info_t* route_forwarding_info = (route_forwarding_info_t*) priv;
    cstring_t intf_name = NULL;

    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(route_forwarding_info->obj, exit, ERROR, "Not able to find the default route info object");
    when_null_trace(data, exit, ERROR, "Invalid data parameter");
    when_str_empty_trace(route_forwarding_info->intf_path, exit, ERROR, "intf path should not be empty");

    if(route_forwarding_info->ip_query != NULL) {
        netmodel_closeQuery(route_forwarding_info->ip_query);
        route_forwarding_info->ip_query = NULL;
    }

    intf_name = amxc_var_dyncast(cstring_t, data);

    if((intf_name == NULL) || (intf_name[0] == '\0')) {
        routing_ipvforwarding_set_gw(route_forwarding_info->obj, NULL);

        free(route_forwarding_info->intf_name);
        route_forwarding_info->intf_name = NULL;
        free(intf_name);
    } else {
        free(route_forwarding_info->intf_name);
        route_forwarding_info->intf_name = intf_name;

        route_forwarding_info->ip_query = netmodel_openQuery_getFirstParameter(route_forwarding_info->intf_path, "routing-manager", "RemoteIPAddress", "netdev-up && ppp", netmodel_traverse_down, routing_ipvforwarding_ppp_ip_changed_cb, (void*) route_forwarding_info);
        if(route_forwarding_info->ip_query == NULL) {
            SAH_TRACEZ_ERROR(ME, "Failed to add a ppp get_ip query to netmodel");
            routing_ipvforwarding_set_status(route_forwarding_info->obj, ROUTER_STATUS_ERROR);
        } else {
            SAH_TRACEZ_INFO(ME, "Successfully added a ppp get_ip query to netmodel, for the default route intf %s", route_forwarding_info->intf_path);
        }
    }
exit:
    return;
}

static void routing_ipvforwarding_ppp_ip_changed_cb(UNUSED const char* const sig_name,
                                                    const amxc_var_t* const data,
                                                    void* const priv) {
    cstring_t default_route_gateway = NULL;
    route_forwarding_info_t* route_forwarding_info = (route_forwarding_info_t*) priv;

    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(data, exit, ERROR, "Invalid data parameter");

    default_route_gateway = amxc_var_dyncast(cstring_t, data);
    (void) routing_ipvforwarding_set_gw(route_forwarding_info->obj, default_route_gateway);
    free(default_route_gateway);
exit:
    return;
}

static amxd_status_t routing_ipvforwarding_enable_gw(amxd_object_t* obj, bool enable) {
    amxd_status_t status = amxd_status_unknown_error;
    route_forwarding_info_t* route_forwarding_info = NULL;
    int status_action = ROUTER_STATUS_ERROR;
    cstring_t current_gw = NULL;

    when_null_trace(obj, exit_ignore, ERROR, "no object found");
    route_forwarding_info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(route_forwarding_info, exit_ignore, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(route_forwarding_info->obj, exit_ignore, ERROR, "route_forwarding_info does not have an obj param");

    if(enable) {
        if(strncmp(amxd_object_get_name(amxd_object_get_parent(obj), AMXD_OBJECT_NAMED), "IPv6", strlen("IPv6")) == 0) {
            current_gw = amxd_object_get_value(cstring_t, route_forwarding_info->obj, "NextHop", NULL);
            when_null_trace(current_gw, exit, ERROR, "Failed to get the param NextHop");
        } else {
            current_gw = amxd_object_get_value(cstring_t, route_forwarding_info->obj, "GatewayIPAddress", NULL);
            when_null_trace(current_gw, exit, ERROR, "Failed to get the param GatewayIPAddress");
        }

        status = routing_ipvforwarding_update_routing_table(route_forwarding_info->obj, (current_gw[0] == '\0' ? "0.0.0.0" : current_gw));
        when_failed(status, exit);
        status_action = ROUTER_STATUS_ENABLED;
    } else {
        status = routing_ipvforwarding_update_routing_table(route_forwarding_info->obj, NULL);
        when_failed(status, exit);
        status_action = ROUTER_STATUS_DISABLED;
    }
    SAH_TRACEZ_INFO(ME, "Successfully changed the state of an ipvforwarding route");
exit:
    routing_ipvforwarding_set_status(route_forwarding_info->obj, status_action);
exit_ignore:
    free(current_gw);
    return status;
}

static amxd_status_t routing_ipvforwarding_set_gw(amxd_object_t* obj, const cstring_t default_route_gateway) {
    amxd_status_t status = amxd_status_unknown_error;
    route_forwarding_info_t* route_forwarding_info = NULL;
    int status_action = ROUTER_STATUS_ERROR;
    amxd_trans_t trans;

    amxd_trans_init(&trans);

    when_null_trace(obj, exit, ERROR, "no object found");
    route_forwarding_info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(route_forwarding_info->obj, exit, ERROR, "route_forwarding_info does not have an obj param");

    status = routing_ipvforwarding_update_routing_table(obj, default_route_gateway);
    when_failed(status, exit);

    amxd_trans_select_object(&trans, obj);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_set_value(cstring_t, &trans, "GatewayIPAddress", (default_route_gateway == NULL ? "" : default_route_gateway));
    status = amxd_trans_apply(&trans, routing_manager_get_dm());
    when_failed_trace(status, exit, ERROR, "Failed to apply the new value for the GatewayIPAddress param")

    status_action = (default_route_gateway == NULL || default_route_gateway[0] == '\0') ? ROUTER_STATUS_DISABLED : ROUTER_STATUS_ENABLED;
    SAH_TRACEZ_INFO(ME, "Successfully set the GatewayIPAddress to '%s'", (default_route_gateway == NULL ? "" : default_route_gateway));
exit:
    amxd_trans_clean(&trans);
    routing_ipvforwarding_set_status(route_forwarding_info->obj, status_action);
    return status;
}

static amxd_status_t routing_ipvforwarding_update_routing_table(amxd_object_t* obj, const cstring_t default_route_gateway) {
    amxd_status_t status = amxd_status_unknown_error;
    route_forwarding_info_t* route_forwarding_info = NULL;

    when_null_trace(obj, exit, ERROR, "no object found");
    route_forwarding_info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(route_forwarding_info, exit, ERROR, "no route_forwarding_info_t found in the object");
    when_null_trace(route_forwarding_info->obj, exit, ERROR, "route_forwarding_info does not have an obj param");

    if((default_route_gateway == NULL) || (default_route_gateway[0] == '\0')) {
        if(route_forwarding_info->last_set_gateway == NULL) {
            status = amxd_status_ok;
            goto exit;
        }
        status = routing_manager_call_ctrl(route_forwarding_info->obj, ROUTING_ROUTER_ACTION_REMOVE);
        free(route_forwarding_info->last_set_gateway);
        route_forwarding_info->last_set_gateway = NULL;
        when_failed_trace(status, exit, ERROR, "Failed to remove a route in the routing table");
    } else {
        if(route_forwarding_info->last_set_gateway != NULL) {
            if((strcmp(route_forwarding_info->last_set_gateway, default_route_gateway) == 0)) {
                status = amxd_status_ok;
                goto exit;
            } else {
                status = routing_manager_call_ctrl(route_forwarding_info->obj, ROUTING_ROUTER_ACTION_REMOVE);
                if(status != amxd_status_ok) {
                    SAH_TRACEZ_ERROR(ME, "Failed to remove the previous route that is getting replaced");
                }
                free(route_forwarding_info->last_set_gateway);
                route_forwarding_info->last_set_gateway = NULL;
            }
        }

        route_forwarding_info->last_set_gateway = strdup(default_route_gateway);
        status = routing_manager_call_ctrl(route_forwarding_info->obj, ROUTING_ROUTER_ACTION_ADD);
        if(status != amxd_status_ok) {
            free(route_forwarding_info->last_set_gateway);
            route_forwarding_info->last_set_gateway = NULL;
            SAH_TRACEZ_ERROR(ME, "Failed to add a route to the routing table");
            goto exit;
        }
    }

    SAH_TRACEZ_INFO(ME, "Successfully handled the GatewayIPAddress '%s'", (default_route_gateway == NULL ? "" : default_route_gateway));
exit:
    return status;
}

void routing_ipvforwarding_handle_netdev_add(amxd_object_t* const obj) {
    bool instance_enabled = false;
    bool parent_enabled = false;
    route_forwarding_info_t* info = NULL;

    when_null_trace(obj, exit, ERROR, "failed to get the obj");

    instance_enabled = amxd_object_get_value(bool, obj, "Enable", NULL);
    parent_enabled = amxd_object_get_value(bool, amxd_object_get_parent(amxd_object_get_parent(obj)), "Enable", NULL);

    info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(info, exit, ERROR, "no route_forwarding_info_t found in the object");
    if(strncmp(amxd_object_get_name(amxd_object_get_parent(obj), AMXD_OBJECT_NAMED), "IPv6", strlen("IPv6")) == 0) {
        info->last_set_gateway = amxd_object_get_value(cstring_t, obj, "NextHop", NULL);
        when_null_trace(info->last_set_gateway, exit, ERROR, "Failed to get the param NextHop");
    } else {
        info->last_set_gateway = amxd_object_get_value(cstring_t, obj, "GatewayIPAddress", NULL);
        when_null_trace(info->last_set_gateway, exit, ERROR, "Failed to get the param GatewayIPAddress");
    }
    routing_ipvforwarding_set_status(obj, instance_enabled && parent_enabled ? ROUTER_STATUS_ENABLED : ROUTER_STATUS_ERROR);
exit:
    return;
}

void routing_ipvforwarding_handle_netdev_remove(amxd_object_t* const obj) {
    route_forwarding_info_t* info = NULL;

    when_null_trace(obj, exit, ERROR, "failed to get the obj");
    routing_ipvforwarding_set_status(obj, ROUTER_STATUS_ERROR);

    info = (route_forwarding_info_t*) obj->priv;
    when_null_trace(info, exit, ERROR, "no route_forwarding_info_t found in the object");
    free(info->last_set_gateway);
    info->last_set_gateway = NULL;
exit:
    return;
}

void routing_ipvforwarding_set_status(amxd_object_t* obj, int status) {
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

    if(amxd_trans_apply(&trans, routing_manager_get_dm()) != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to apply the transaction for setting the status");
    }

    amxd_trans_clean(&trans);
}

void routing_ipvforwarding_init(void) {
    amxd_object_t* router_obj = amxd_dm_findf(routing_manager_get_dm(), "Routing.Router.");
    route_forwarding_info_t* info = NULL;
    bool enable = false;

    amxd_object_iterate(instance, it, router_obj) {
        amxd_object_t* router_inst = amxc_container_of(it, amxd_object_t, it);
        amxd_object_t* ipvforwarding_obj = NULL;
        amxd_object_t* ipvforwarding_inst = NULL;

        enable = amxd_object_get_value(bool, router_inst, "Enable", NULL);
        routing_ipvforwarding_set_status(router_inst, (enable == 1 ? ROUTER_STATUS_ENABLED : ROUTER_STATUS_DISABLED));

        ipvforwarding_obj = amxd_object_get(router_inst, "IPv4Forwarding");
        amxd_object_iterate(instance, it2, ipvforwarding_obj) {
            ipvforwarding_inst = amxc_container_of(it2, amxd_object_t, it);
            info = (route_forwarding_info_t*) ipvforwarding_inst->priv;
            if(info == NULL) {
                when_failed_trace(route_forwarding_info_create(ipvforwarding_inst), exit, ERROR, "Failed to create a route forwarding instance");
                routing_ipvforwarding_enable_query(ipvforwarding_inst);
            }
        }

        ipvforwarding_obj = amxd_object_get(router_inst, "IPv6Forwarding");
        amxd_object_iterate(instance, it2, ipvforwarding_obj) {
            ipvforwarding_inst = amxc_container_of(it2, amxd_object_t, it);
            info = (route_forwarding_info_t*) ipvforwarding_inst->priv;
            if(info == NULL) {
                when_failed_trace(route_forwarding_info_create(ipvforwarding_inst), exit, ERROR, "Failed to create a route forwarding instance");
                routing_ipvforwarding_enable_query(ipvforwarding_inst);
            }
        }
    }
exit:
    return;
}

void routing_ipvforwarding_cleanup(void) {
    amxd_object_t* router_obj = amxd_dm_findf(routing_manager_get_dm(), "Routing.Router.");
    amxd_object_iterate(instance, it, router_obj) {
        amxd_object_t* router_inst = amxc_container_of(it, amxd_object_t, it);
        amxd_object_t* ipvforwarding_obj = NULL;
        amxd_object_t* ipvforwarding_inst = NULL;

        ipvforwarding_obj = amxd_object_get(router_inst, "IPv4Forwarding");
        amxd_object_iterate(instance, it2, ipvforwarding_obj) {
            ipvforwarding_inst = amxc_container_of(it2, amxd_object_t, it);
            routing_ipvforwarding_disable_query(ipvforwarding_inst);
            route_forwarding_info_clear(ipvforwarding_inst);
        }

        ipvforwarding_obj = amxd_object_get(router_inst, "IPv6Forwarding");
        amxd_object_iterate(instance, it2, ipvforwarding_obj) {
            ipvforwarding_inst = amxc_container_of(it2, amxd_object_t, it);
            routing_ipvforwarding_disable_query(ipvforwarding_inst);
            route_forwarding_info_clear(ipvforwarding_inst);
        }
    }
}

void _routing_ipvforwarding_global_enable_changed(UNUSED const char* const sig_name,
                                                  const amxc_var_t* const data,
                                                  UNUSED void* const priv) {
    amxd_object_t* router_inst = NULL;
    bool enable = false;

    router_inst = amxd_dm_findf(routing_manager_get_dm(), "%s", GETP_CHAR(data, "path"));
    when_null(router_inst, exit);

    enable = amxd_object_get_value(bool, router_inst, "Enable", NULL);
    update_childs_enable_param(amxd_object_get(router_inst, "IPv4Forwarding"), enable);
    update_childs_enable_param(amxd_object_get(router_inst, "IPv6Forwarding"), enable);
    routing_ipvforwarding_set_status(router_inst, (enable == 1 ? ROUTER_STATUS_ENABLED : ROUTER_STATUS_DISABLED));
exit:
    return;
}

static void update_childs_enable_param(amxd_object_t* router_ipvX_forwarding_obj, bool parent_enabled) {
    amxd_object_t* router_ipvX_forwarding_inst = NULL;
    bool instance_enable = false;

    amxd_object_iterate(instance, it, router_ipvX_forwarding_obj) {
        router_ipvX_forwarding_inst = amxc_container_of(it, amxd_object_t, it);
        instance_enable = amxd_object_get_value(bool, router_ipvX_forwarding_inst, "Enable", NULL);
        if(instance_enable) {
            if(parent_enabled == true) {
                routing_ipvforwarding_enable_query(router_ipvX_forwarding_inst);
            } else {
                routing_ipvforwarding_disable_query(router_ipvX_forwarding_inst);
            }
        }
    }
}

void _routing_ipvforwarding_enable_changed(UNUSED const char* const sig_name,
                                           const amxc_var_t* const data,
                                           UNUSED void* const priv) {
    route_forwarding_info_t* info = NULL;
    amxd_object_t* instance = amxd_dm_signal_get_object(routing_manager_get_dm(), data);
    bool is_enabled = false;
    bool parent_enabled = false;

    when_null_trace(instance, exit, ERROR, "Failed to find the changed instance");
    info = (route_forwarding_info_t*) instance->priv;

    if((info != NULL) && (info->changed_by_netdev == 1)) {
        info->changed_by_netdev = false;
        goto exit;
    }
    parent_enabled = amxd_object_get_value(bool, amxd_object_get_parent(amxd_object_get_parent(instance)), "Enable", NULL);
    is_enabled = amxd_object_get_value(bool, instance, "Enable", NULL);
    if(is_enabled) {
        routing_ipvforwarding_enable_query(instance);
    } else if(parent_enabled) {
        routing_ipvforwarding_disable_query(instance);
    }
exit:
    return;
}

void _routing_ipvforwarding_added(UNUSED const char* const sig_name,
                                  const amxc_var_t* const data,
                                  UNUSED void* const priv) {
    amxd_object_t* obj = amxd_dm_signal_get_object(routing_manager_get_dm(), data);
    amxd_object_t* instance = amxd_object_get_instance(obj, NULL, GET_UINT32(data, "index"));

    when_null_trace(instance, exit, ERROR, "Failed to find the added instance");
    if(instance->priv == NULL) {
        when_failed_trace(route_forwarding_info_create(instance), exit, ERROR, "Failed to create a route forwarding instance");
        routing_ipvforwarding_enable_query(instance);
    }
exit:
    return;
}

void _routing_ipvforwarding_changed_interface(UNUSED const char* const sig_name,
                                              const amxc_var_t* const data,
                                              UNUSED void* const priv) {
    amxd_object_t* instance = amxd_dm_signal_get_object(routing_manager_get_dm(), data);

    when_null_trace(instance, exit, ERROR, "Failed to find the changed instance");

    routing_ipvforwarding_disable_query(instance);
    routing_ipvforwarding_enable_query(instance);
exit:
    return;
}

static void update_is_static_route_param(amxd_object_t* instance) {
    amxd_trans_t trans;
    bool static_route_value = false;
    cstring_t new_origin_value = NULL;
    bool is_static = false;
    amxd_param_t* param = NULL;

    when_null_trace(instance, exit, ERROR, "Failed to find the added instance");
    param = amxd_object_get_param_def(instance, "StaticRoute");
    when_null(param, exit);

    static_route_value = amxd_object_get_value(bool, instance, "StaticRoute", NULL);
    new_origin_value = amxd_object_get_value(cstring_t, instance, "Origin", NULL);
    when_str_empty_trace(new_origin_value, exit, ERROR, "Invalid new origin value");
    is_static = (strcmp(new_origin_value, "Static") == 0);
    if(is_static != static_route_value) {
        amxd_trans_init(&trans);

        amxd_trans_select_object(&trans, instance);
        amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
        amxd_trans_set_value(bool, &trans, "StaticRoute", is_static);
        if(amxd_trans_apply(&trans, routing_manager_get_dm()) != amxd_status_ok) {
            SAH_TRACEZ_ERROR(ME, "Failed to change the StaticRoute value");
        }
        amxd_trans_clean(&trans);
    }

exit:
    free(new_origin_value);
}