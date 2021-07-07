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
#include "routing_manager_priv.h"
#include "subscription_manager_priv.h"
#include "data_model_interface.h"

#include <amxo/amxo.h>
#include <amxo/amxo_types.h>

#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>


#define DEFAULT_TIME_OUT 5

#define INSTANCE_ADDED_NOTIFICATION_PAYLOAD "dm:instance-added"
#define INSTANCE_REMOVED_NOTIFICATION_PAYLOAD "dm:instance-removed"

typedef struct _router_lut_entry {
    router_t router;
    amxc_htable_it_t it;
} router_lut_entry_t;

static void remove_router_lut_entry(UNUSED const char* key, amxc_htable_it_t* hit) {
    router_lut_entry_t* entry = NULL;
    rmi_return_code_t result;

    entry = amxc_container_of(hit, router_lut_entry_t, it);

    amxc_htable_it_take(hit);

    result = router_destructor(&entry->router);
    assert(result == rmi_ok);
    free(entry);
}

typedef struct _subscription_data {
    const char* object_path;
    const char* expression;
    amxp_slot_fn_t cb_fn;
} subscription_data_t;

static void assert_notification_field(const amxc_var_t* const data,
                                      const char* expected_notification) {
    const amxc_htable_t* htable = amxc_var_get_const_amxc_htable_t(data);
    amxc_htable_it_t* notification_entry = amxc_htable_get(htable, "notification");
    assert(notification_entry != NULL && "Data should contain notification field");

    amxc_var_t* notification_value = amxc_var_from_htable_it(notification_entry);
    assert(amxc_var_type_of(notification_value) == AMXC_VAR_ID_CSTRING && "Notification value should be a string");
    const char* notification_message = amxc_var_constcast(cstring_t, notification_value);

    assert(strncmp(notification_message, expected_notification, strlen(expected_notification)) == 0
           && "Notification didn't match expected");
}

void callback_netdev_link_ipv4_route_added_event(UNUSED const char* const sig_name,
                                                 const amxc_var_t* const data,
                                                 void* const priv) {
    routing_manager_t* manager = NULL;

    // Defensive programming: check our assumptions before doing anything
    assert_notification_field(data, INSTANCE_ADDED_NOTIFICATION_PAYLOAD);

    SAH_TRACEZ_INFO(ME, "NetDev IPv4 Route added");

    manager = (routing_manager_t*) priv;
    assert(manager != NULL);

    assert(manager->ipv4_routes != NULL);
    if(ipv4_routes_add_route(manager->ipv4_routes,
                             &(manager->data_model_interface),
                             data) != 0) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv4 Route added event callback failed");
        return;
    }
}

void callback_netdev_link_ipv4_route_removed_event(UNUSED const char* const sig_name,
                                                   const amxc_var_t* const data,
                                                   void* const priv) {
    routing_manager_t* manager = NULL;

    // Defensive programming: check our assumptions before doing anything
    assert_notification_field(data, INSTANCE_REMOVED_NOTIFICATION_PAYLOAD);

    SAH_TRACEZ_INFO(ME, "NetDev IPv4 Route removed");

    manager = (routing_manager_t*) priv;
    assert(manager != NULL);

    assert(manager->ipv4_routes != NULL);
    if(ipv4_routes_remove_route(manager->ipv4_routes,
                                &(manager->data_model_interface),
                                data) != 0) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv4 Route removed event callback failed");
        return;
    }
}

void callback_netdev_link_ipv6_route_added_event(UNUSED const char* const sig_name,
                                                 const amxc_var_t* const data,
                                                 void* const priv) {
    routing_manager_t* manager = NULL;

    // Defensive programming: check our assumptions before doing anything
    assert_notification_field(data, INSTANCE_ADDED_NOTIFICATION_PAYLOAD);

    SAH_TRACEZ_INFO(ME, "NetDev IPv6 Route added");

    manager = (routing_manager_t*) priv;
    assert(manager != NULL);

    assert(manager->ipv6_routes != NULL);
    if(ipv6_routes_add_route(manager->ipv6_routes,
                             &(manager->data_model_interface),
                             data) != (int) rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv6 Route added event callback failed");
        return;
    }
}

void callback_netdev_link_ipv6_route_removed_event(UNUSED const char* const sig_name,
                                                   const amxc_var_t* const data,
                                                   void* const priv) {
    routing_manager_t* manager = NULL;

    // Defensive programming: check our assumptions before doing anything
    assert_notification_field(data, INSTANCE_REMOVED_NOTIFICATION_PAYLOAD);

    SAH_TRACEZ_INFO(ME, "NetDev IPv6 Route removed");

    manager = (routing_manager_t*) priv;
    assert(manager != NULL);

    assert(manager->ipv6_routes != NULL);
    if(ipv6_routes_remove_route(manager->ipv6_routes,
                                &(manager->data_model_interface),
                                data) != (int) rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "NetDev IPv6 Route removed event callback failed");
        return;
    }
}

static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser) {
    amxo_connection_t* context = NULL;

    amxc_llist_iterate(it, parser->connections) {
        context = amxc_llist_it_get_data(it, amxo_connection_t, it);

        if(context != NULL) {
            SAH_TRACEZ_INFO(ME, "Context URI: %s", context->uri);
            break;
        }
    }
    return context ? (amxb_bus_ctx_t*) context->priv : NULL;
}

static rmi_return_code_t add_routing_instance(routing_manager_t* self,
                                              const char* router_name,
                                              amxc_var_t* variables) {
    router_lut_entry_t* entry = NULL;
    int result = 0;

    entry = (router_lut_entry_t*) malloc(sizeof(router_lut_entry_t));
    assert(entry != NULL);
    result = amxc_htable_it_init(&(entry->it));
    assert(result == 0);

    if(router_constructor(&entry->router,
                          &self->data_model_interface,
                          router_name,
                          variables) != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to create routing instance %s to add to Router LUT", router_name);
        goto error_exit;
    }

    result = amxc_htable_insert(&self->router_lut, router_name, &entry->it);
    assert(result == 0);

    return rmi_ok;

error_exit:
    free(entry);

    return rmi_error;
}

static rmi_return_code_t init_routing_manager_data_model(routing_manager_t* self) {
    // Main routing table is always present, so init self one as such
    rmi_return_code_t return_value = add_routing_instance(self, "main", NULL);
    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to initialize routing manager data model");
        return rmi_error;
    }

    return rmi_ok;
}

static rmi_return_code_t netdev_subscriptions_for_routing_manager(routing_manager_t* routing_manager) {
    rmi_return_code_t retcode = rmi_error;
    int retval = -1;
    amxb_subscription_t* subscription = NULL;
    subscription_data_t subs[] = {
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
        }
    };

    retcode = rmi_error;
    for(uint32_t i = 0; i < sizeof(subs) / sizeof(subs[0]); i++) {
        retval = amxb_subscription_new(&subscription, routing_manager->context,
                                       subs[i].object_path, subs[i].expression,
                                       subs[i].cb_fn, routing_manager);
        when_failed(retval, leave);
        retval = subscription_manager_add(&routing_manager->subscription_manager, subscription);
        if(retval != 0) {
            goto leave;
        }
    }
    retcode = rmi_ok;

leave:
    if(retcode != rmi_ok) {
        subscription_manager_clean(&routing_manager->subscription_manager);
    }
    return retcode;
}

rmi_return_code_t routing_manager_constructor(routing_manager_t* routing_manager, amxd_dm_t* data_model, amxo_parser_t* parser) {
    rmi_return_code_t result;
    SAH_TRACEZ_INFO(ME, "Constructing routing_manager object");

    amxc_llist_init(&routing_manager->subscription_manager);
    amxc_htable_init(&routing_manager->router_lut, 8);

    routing_manager->data_model = data_model;
    routing_manager->parser = parser;
    routing_manager->context = resolve_context(parser);

    if(routing_manager->context == NULL) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to resolve a bus context");
        goto error_exit;
    }

    if(data_model_interface_constructor(&(routing_manager->data_model_interface),
                                        parser) != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to construct data_model_interface");
        goto error_exit;
    }

    if(ipv4_routes_constructor_new(&(routing_manager->ipv4_routes),
                                   routing_manager->context) != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to construct ipv4_routes object");
        goto clean_up_on_error_1; // If constructor new failed, all side effects should've been cleaned up
    }

    if(ipv6_routes_constructor_new(&(routing_manager->ipv6_routes),
                                   routing_manager->context) != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to construct ipv6_routes object");
        goto clean_up_on_error_2; // If constructor new failed, all side effects should've been cleaned up
    }

    if(init_routing_manager_data_model(routing_manager) != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor data model initialization failed");
        goto clean_up_on_error_3;
    }

    if(netdev_subscriptions_for_routing_manager(routing_manager) != (int) rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to subscribe to all netdev topics");
        goto clean_up_on_error_3;
    }

    if(ipv4_routes_initial_route_population(routing_manager->ipv4_routes,
                                            &routing_manager->data_model_interface) != (int) rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to populate initial ipv4 forwarding");
        goto clean_up_on_error_3;
    }

    if(ipv6_routes_initial_route_population(routing_manager->ipv6_routes,
                                            &routing_manager->data_model_interface) != (int) rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Routing manager constructor failed to populate initial ipv6 forwarding");
        goto clean_up_on_error_3;
    }

    SAH_TRACEZ_INFO(ME, "Constructed routing_manager object");

    return rmi_ok;

clean_up_on_error_3:
    result = ipv6_routes_destructor_delete(&(routing_manager->ipv6_routes));
    assert(result == rmi_ok);
clean_up_on_error_2:
    result = ipv4_routes_destructor_delete(&(routing_manager->ipv4_routes));
    assert(result == rmi_ok);
clean_up_on_error_1:
    result = data_model_interface_destructor(&(routing_manager->data_model_interface));
    assert(result == rmi_ok);
error_exit:
    routing_manager->data_model = NULL;
    routing_manager->parser = NULL;
    routing_manager->context = NULL;

    return rmi_error;
}

rmi_return_code_t routing_manager_destructor(routing_manager_t* routing_manager) {
    rmi_return_code_t return_value;
    rmi_return_code_t function_result = rmi_ok;

    subscription_manager_clean(&routing_manager->subscription_manager);

    amxc_htable_clean(&routing_manager->router_lut, remove_router_lut_entry);

    return_value = data_model_interface_destructor(&(routing_manager->data_model_interface));
    if(return_value != rmi_ok) {
        function_result = rmi_error;
    }

    return_value = ipv4_routes_destructor_delete(&(routing_manager->ipv4_routes));
    if(return_value != rmi_ok) {
        function_result = rmi_error;
    }

    return_value = ipv6_routes_destructor_delete(&(routing_manager->ipv6_routes));
    if(return_value != rmi_ok) {
        function_result = rmi_error;
    }


    if(function_result != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to properly deconstruct routing_manager object");
    }
    return function_result;
}

