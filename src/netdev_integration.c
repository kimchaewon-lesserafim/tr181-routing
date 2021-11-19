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

#include "common.h"
#include "netdev_integration.h"
#include "routing_manager.h"
#include "subscription_manager.h"

#include <amxc/amxc.h>
#include <amxb/amxb.h>
#include <amxo/amxo.h>
#include <amxo/amxo_types.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define NETDEV_SUBSCRIPTION_COUNT (6)
#define NETDEV_LINK_INDEX_OFFSET (2)

typedef struct _subscription_data {
    const char* object_path;
    const char* expression;
    amxp_slot_fn_t cb_fn;
} subscription_data_t;

typedef struct {
    char* interface;
    amxc_htable_it_t it;
} interface_t;

static amxc_htable_t interfaces;

static void callback_netdev_link_ipv4_route_added_event(const char* const sig_name,
                                                        const amxc_var_t* const data,
                                                        void* const priv);
static void callback_netdev_link_ipv4_route_removed_event(const char* const sig_name,
                                                          const amxc_var_t* const data,
                                                          void* const priv);
static void callback_netdev_link_ipv6_route_added_event(const char* const sig_name,
                                                        const amxc_var_t* const data,
                                                        void* const priv);
static void callback_netdev_link_ipv6_route_removed_event(const char* const sig_name,
                                                          const amxc_var_t* const data,
                                                          void* const priv);
static void callback_netdev_link_ipv4_addr_removed_event(UNUSED const char* const sig_name,
                                                         const amxc_var_t* const data,
                                                         void* const priv);
static void callback_netdev_link_ipv4_addr_added_event(UNUSED const char* const sig_name,
                                                       const amxc_var_t* const data,
                                                       void* const priv);

static void interface_item_deleter(const char* key, amxc_htable_it_t* iter);
static const char* interface_item_add(const char* path, char* interface);

static const subscription_data_t netdev_subscription[NETDEV_SUBSCRIPTION_COUNT] = {
    {
        "NetDev.Link.",
        "notification == 'dm:instance-added' &&"
        "path matches 'NetDev\\.Link\\.[0-9]+\\.IPv4Route\\.'",
        callback_netdev_link_ipv4_route_added_event
    },
    {
        "NetDev.Link.",
        "notification == 'dm:instance-removed' &&"
        "path matches 'NetDev\\.Link\\.[0-9]+\\.IPv4Route\\.'",
        callback_netdev_link_ipv4_route_removed_event
    },
    {
        "NetDev.Link.",
        "notification == 'dm:instance-added' &&"
        "path matches 'NetDev\\.Link\\.[0-9]+\\.IPv6Route\\.'",
        callback_netdev_link_ipv6_route_added_event
    },
    {
        "NetDev.Link.",
        "notification == 'dm:instance-removed' &&"
        "path matches 'NetDev\\.Link\\.[0-9]+\\.IPv6Route\\.'",
        callback_netdev_link_ipv6_route_removed_event
    },
    {
        "NetDev.Link.",
        "notification == 'dm:instance-removed' &&"
        "path matches 'NetDev\\.Link\\.[0-9]+\\.IPv4Addr\\.'",
        callback_netdev_link_ipv4_addr_removed_event
    },
    {
        "NetDev.Link.",
        "notification == 'dm:instance-added' &&"
        "path matches 'NetDev\\.Link\\.[0-9]+\\.IPv4Addr\\.'",
        callback_netdev_link_ipv4_addr_added_event
    },
};



void netdev_integration_init(void) {
    amxc_htable_init(&interfaces, 0);
}

void netdev_integration_cleanup(void) {
    amxc_htable_clean(&interfaces, interface_item_deleter);
}


rmi_return_code_t netdev_subscribe_events(routing_manager_t* rm) {
    rmi_return_code_t rc = rmi_error;
    amxb_subscription_t* subscription = NULL;

    when_null(rm, exit);

    for(int i = 0; i < NETDEV_SUBSCRIPTION_COUNT; ++i) {
        when_failed_l(amxb_subscription_new(&subscription,
                                            routing_manager_get_context(),
                                            netdev_subscription[i].object_path,
                                            netdev_subscription[i].expression,
                                            netdev_subscription[i].cb_fn, rm),
                      exit,
                      "Cannot subscribe  for NetDev event: [path=%s,expression=%s]",
                      netdev_subscription[i].object_path,
                      netdev_subscription[i].expression);

        when_failed(subscription_manager_add(&rm->subscription_manager, subscription), exit);
    }
    rc = rmi_ok;
exit:
    return rc;
}

int netdev_link_from_path(const char* path) {
    int index = 0;
    amxc_string_t str;
    amxc_llist_t words;

    amxc_string_init(&str, 0);
    amxc_llist_init(&words);

    when_null(path, exit);
    amxc_string_set(&str, path);
    if(AMXC_STRING_SPLIT_OK == amxc_string_split_to_llist(&str, &words, '.')) {
        const char* netdev_index_word = amxc_string_get_text_from_llist(&words, NETDEV_LINK_INDEX_OFFSET);
        if(NULL != netdev_index_word) {
            index = atoi(netdev_index_word);
        }
    }

exit:
    amxc_llist_clean(&words, amxc_string_list_it_free);
    amxc_string_clean(&str);
    return index;
}

char* netdev_get_interface(int link) {
    amxc_var_t query;
    amxc_string_t path;
    char* interface = NULL;
    amxc_var_init(&query);
    amxc_string_init(&path, 0);

    amxc_string_setf(&path, "NetDev.Link.%d.", link);
    if(AMXB_STATUS_OK == amxb_get(routing_manager_get_context(), amxc_string_get(&path, 0), 0, &query, 10)) {
        const amxc_llist_t* query_items = amxc_var_constcast(amxc_llist_t, &query);
        amxc_llist_it_t* items = amxc_llist_get_first(query_items);
        if(NULL != items) {
            amxc_var_t* netdev_item = amxc_container_of(items, amxc_var_t, lit);
            amxc_var_t* object = amxc_var_get_first(netdev_item);
            amxc_var_t* name = amxc_var_get_path(object, "Name", AMXC_VAR_FLAG_DEFAULT);
            interface = amxc_var_get_cstring_t(name);
        }
    }

    amxc_string_clean(&path);
    amxc_var_clean(&query);
    return interface;
}

const char* netdev_get_interface_from_path(const char* path) {
    const char* interface = NULL;
    amxc_htable_it_t* iter = NULL;
    when_null(path, exit);

    iter = amxc_htable_get(&interfaces, path);

    if(NULL == iter) {
        int index = netdev_link_from_path(path);
        interface = interface_item_add(path, netdev_get_interface(index));
    } else {
        interface_t* intf = amxc_container_of(iter, interface_t, it);
        interface = intf->interface;
    }
exit:
    return interface;
}


static void callback_netdev_link_ipv4_route_added_event(UNUSED const char* const sig_name,
                                                        const amxc_var_t* const data,
                                                        void* const priv) {
    routing_manager_t* manager = (routing_manager_t*) priv;

    when_null(manager, exit);

    SAH_TRACEZ_INFO(ME, "NetDev IPv4 Route added");

    if(rmi_ok != ipv4_routes_add_route(&manager->ipv4_routes, data)) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv4 Route added event callback failed");
    }

exit:
    return;
}

static void callback_netdev_link_ipv4_route_removed_event(UNUSED const char* const sig_name,
                                                          const amxc_var_t* const data,
                                                          void* const priv) {
    routing_manager_t* manager = (routing_manager_t*) priv;

    when_null(manager, exit);

    SAH_TRACEZ_INFO(ME, "NetDev IPv4 Route remove");
    if(rmi_ok != ipv4_routes_remove_route(&manager->ipv4_routes, data)) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv4 Route removed event callback failed");
    }

exit:
    return;
}

static void callback_netdev_link_ipv4_addr_removed_event(UNUSED const char* const sig_name,
                                                         const amxc_var_t* const data,
                                                         void* const priv) {
    routing_manager_t* manager = (routing_manager_t*) priv;
    const char* netdev_path = GETP_CHAR(data, "path");

    when_null(manager, exit);
    SAH_TRACEZ_INFO(ME, "IPv4Address item removed %s", netdev_path);
    routing_manager_enable_cb(false);
    route_event_manager_set_object_enable(&manager->ipv4_routes.route_event_manager, netdev_path, false);
    routing_manager_enable_cb(true);
exit:
    return;
}

static void callback_netdev_link_ipv4_addr_added_event(UNUSED const char* const sig_name,
                                                       const amxc_var_t* const data,
                                                       void* const priv) {
    routing_manager_t* manager = (routing_manager_t*) priv;
    const char* netdev_path = GETP_CHAR(data, "path");

    when_null(manager, exit);
    SAH_TRACEZ_INFO(ME, "IPv4Address item added %s", netdev_path);
    routing_manager_enable_cb(false);
    route_event_manager_set_object_enable(&manager->ipv4_routes.route_event_manager, netdev_path, true);
    routing_manager_enable_cb(true);
exit:
    return;
}

static void callback_netdev_link_ipv6_route_added_event(UNUSED const char* const sig_name,
                                                        const amxc_var_t* const data,
                                                        void* const priv) {
    routing_manager_t* manager = (routing_manager_t*) priv;

    when_null(manager, exit);

    SAH_TRACEZ_INFO(ME, "NetDev IPv6 Route add");
    if(rmi_ok != ipv6_routes_add_route(&manager->ipv6_routes, data)) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv6 Route add event callback failed");
    }

exit:
    return;
}

static void callback_netdev_link_ipv6_route_removed_event(UNUSED const char* const sig_name,
                                                          const amxc_var_t* const data,
                                                          void* const priv) {
    routing_manager_t* manager = (routing_manager_t*) priv;

    when_null(manager, exit);

    SAH_TRACEZ_INFO(ME, "NetDev IPv6 Route remove");
    if(rmi_ok != ipv6_routes_remove_route(&manager->ipv6_routes, data)) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv6 Route remove event callback failed");
    }

exit:
    return;
}

static void interface_item_deleter(UNUSED const char* key, amxc_htable_it_t* iter) {
    interface_t* intf = amxc_container_of(iter, interface_t, it);
    if(NULL != intf) {
        free(intf->interface);
        free(intf);
    }
}

static const char* interface_item_add(const char* path, char* interface) {
    interface_t* item = (interface_t*) calloc(1, sizeof(interface_t));
    when_null(path, error);
    when_null(interface, error);
    when_null(item, error);

    item->interface = interface;
    amxc_htable_insert(&interfaces, path, &item->it);
    return item->interface;

error:
    free(interface);
    free(item);
    return NULL;
}