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
#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>

#include <amxo/amxo.h>

#include "routing_manager_priv.h"
#include "test_netdev_route_events.h"
#include "test_netdev_event_data.h"

#include "../common/test_helper.h"
#include "../common/mock_subscriptions.h"
#include "test_amxb_add_interceptor.h"
#include "test_amxb_del_interceptor.h"

#include <string.h>


#define UNUSED __attribute__((unused))

static amx_test_environment_t test_environment;

int test_group_setup(UNUSED void** state) {
    const char* odls[] = {
        "./mock_netdev.odl",
        "./test.odl"
    };
    const size_t num_odls = sizeof(odls) / sizeof(odls[0]);

    if(setup_environment_with_multiple_odl(odls,
                                           num_odls,
                                           &test_environment) != 0) {
        goto error_exit;
    }

    when_failed(amxb_add_interceptor_init(), error_exit);
    when_failed(amxb_del_interceptor_init(), error_exit);

    if(mock_subscriptions_init() != 0) {
        goto error_cleanup_1;
    }

    /*if (_routing_manager_main(AMXO_START,
                              &test_environment.dm,
                              &test_environment.parser) != 0) {
        goto error_cleanup_1;
       }*/

    return 0;

error_cleanup_1:
    clean_environment(&test_environment);
error_exit:
    return -1;
}

int test_group_teardown(UNUSED void** state) {
    int return_value = 0;

    // It is possible that the test setup has failed, which leaves the environment in a non setup state.
    if(!environment_is_setup(&test_environment)) {
        return 0;
    }

    if(amxb_add_interceptor_clear() != 0) {
        return_value = -1;
    }

    if(amxb_del_interceptor_clear() != 0) {
        return_value = -1;
    }

    /*if (_routing_manager_main(AMXO_STOP,
                              &test_environment.dm,
                              &test_environment.parser) != 0) {
        return_value = -1;
       }*/
    if(mock_subscriptions_clean() != 0) {
        return_value = -1;
    }

    if(clean_environment(&test_environment) != 0) {
        return_value = -1;
    }

    return return_value;
}

int netdev_event_test_setup(UNUSED void** state) {
    amxb_add_interceptor_clear();
    amxb_del_interceptor_clear();

    return _routing_manager_main(AMXO_START, &test_environment.dm, &test_environment.parser);
}

int netdev_event_test_teardown(UNUSED void** state) {
    int return_value = _routing_manager_main(AMXO_STOP, &test_environment.dm, &test_environment.parser);
    amxb_add_interceptor_clear(); // Clear all intercepted calls _AFTER_ teardown of plugin
    amxb_del_interceptor_clear();
    return return_value;
}

void test_startup_subscribes_on_route_events(UNUSED void** state) {
    amxc_llist_t* subscriptions_made = mock_subscriptions_get_subscription_entries();

    bool ipv4_route_added_cb_found = false;
    bool ipv4_route_removed_cb_found = false;
    amxc_llist_for_each(it, subscriptions_made) {
        amxp_slot_fn_t cb = mock_subscriptions_entry_it_get_slot_cb(it);

        ipv4_route_added_cb_found |= (cb == &callback_netdev_link_ipv4_route_added_event);
        ipv4_route_removed_cb_found |= (cb == &callback_netdev_link_ipv4_route_removed_event);
    }

    assert_true(ipv4_route_added_cb_found);
    assert_true(ipv4_route_removed_cb_found);
}

void test_stop_unsubscribes_from_route_events(UNUSED void** state) {
    assert_return_code(_routing_manager_main(AMXO_STOP, &test_environment.dm, &test_environment.parser), 0);

    amxc_llist_t* subscriptions_made = mock_subscriptions_get_subscription_entries();

    amxc_llist_for_each(it, subscriptions_made) {
        amxp_slot_fn_t cb = mock_subscriptions_entry_it_get_slot_cb(it);

        assert_ptr_not_equal(cb, &callback_netdev_link_ipv4_route_added_event);
        assert_ptr_not_equal(cb, &callback_netdev_link_ipv4_route_removed_event);
    }
}

static void* get_priv_data_from_ipv4_route_added_subscription() {
    amxc_llist_t* subscriptions_made = mock_subscriptions_get_subscription_entries();

    amxc_llist_for_each(it, subscriptions_made) {
        amxp_slot_fn_t cb = mock_subscriptions_entry_it_get_slot_cb(it);

        if(cb != &callback_netdev_link_ipv4_route_added_event) {
            continue;
        }

        return mock_subscription_entry_it_get_priv(it);
    }

    return NULL;
}

static int trigger_netdev_link_ipv4_route_callback(uint32_t index,
                                                   const char* object,
                                                   const char* destination,
                                                   const char* gateway,
                                                   uint8_t bitlength,
                                                   uint32_t priority,
                                                   const char* table,
                                                   const char* protocol) {
    void* event_priv = get_priv_data_from_ipv4_route_added_subscription();
    assert_non_null(event_priv);

    amxc_var_t* event_data;
    int return_code = create_netdev_link_ipv4_route_added_data(
        &event_data,
        index,
        object,
        destination,
        gateway,
        bitlength,
        priority,
        table,
        protocol);

    callback_netdev_link_ipv4_route_added_event(NULL,
                                                event_data,
                                                event_priv);

    amxc_var_delete(&event_data);

    return return_code;
}

void test_if_ipv4_forwarding_gets_added_after_netdev_added_event(UNUSED void** state) {
    // It is important to clear all interceptors before executing the event cb
    amxb_add_interceptor_clear();

    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           1,
                           "NetDev.Link.1.IPv4Route.",
                           "192.168.0.1",
                           "192.168.1.100",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    // Since only the netdev ipv4 route added callback is called, the expectation is_static_route
    // that only one instance is added to the IPv4Forwarding multi instance object (and succeeded)
    amxc_llist_t* intercepted_calls;
    amxb_add_interceptor_get_intercepted_calls(&intercepted_calls);
    assert_non_null(intercepted_calls);
    assert_int_equal(amxc_llist_size(intercepted_calls), 1);

    amxc_llist_it_t* call_it = amxc_llist_get_first(intercepted_calls);
    amxb_add_call_params_t* params = amxc_container_of(call_it, amxb_add_call_params_t, it);
    assert_string_equal(params->object, "Routing.Router.main.IPv4Forwarding");
    assert_return_code(params->return_value, 0);

    amxc_llist_delete(&intercepted_calls, llist_it_amxb_add_call_params_delete);
}

void test_ipv4_forwarding_add_data_matches_input(UNUSED void** state) {
    // It is important to clear all interceptors before executing the event cb
    amxb_add_interceptor_clear();

    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           1,
                           "NetDev.Link.1.IPv4Route.",
                           "80.80.80.81",
                           "111.222.111.222",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    amxc_llist_t* intercepted_calls;
    amxb_add_interceptor_get_intercepted_calls(&intercepted_calls);
    assert_non_null(intercepted_calls);
    assert_int_equal(amxc_llist_size(intercepted_calls), 1);

    amxc_llist_it_t* call_it = amxc_llist_get_first(intercepted_calls);
    amxb_add_call_params_t* params = amxc_container_of(call_it, amxb_add_call_params_t, it);

    // DestIPAddress
    amxc_var_t* destination_var = amxc_var_get_key(params->values,
                                                   "DestIPAddress",
                                                   AMXC_VAR_FLAG_DEFAULT);
    const char* destination = amxc_var_constcast(cstring_t, destination_var);
    assert_string_equal(destination, "80.80.80.81");

    // DestSubnetMask (-> result from bit_length)
    amxc_var_t* dest_subnetmask_var = amxc_var_get_key(params->values,
                                                       "DestSubnetMask",
                                                       AMXC_VAR_FLAG_DEFAULT);
    const char* subnet_mask = amxc_var_constcast(cstring_t, dest_subnetmask_var);
    assert_string_equal(subnet_mask, "255.255.255.0");

    // GatewayIPAddress
    amxc_var_t* gateway_var = amxc_var_get_key(params->values,
                                               "GatewayIPAddress",
                                               AMXC_VAR_FLAG_DEFAULT);
    const char* gateway = amxc_var_constcast(cstring_t, gateway_var);
    assert_string_equal(gateway, "111.222.111.222");

    // ForwardingMetric
    amxc_var_t* forwarding_metric_var = amxc_var_get_key(params->values,
                                                         "ForwardingMetric",
                                                         AMXC_VAR_FLAG_DEFAULT);
    int32_t forwarding_metric = amxc_var_constcast(int32_t, forwarding_metric_var);
    assert_int_equal(forwarding_metric, -1);

    // StaticRoute
    amxc_var_t* static_route_var = amxc_var_get_key(params->values,
                                                    "StaticRoute",
                                                    AMXC_VAR_FLAG_DEFAULT);
    bool static_route = amxc_var_constcast(bool, static_route_var);
    assert_false(static_route); // -> Protocol = boot means not a static route

    // Check if the add actually succeeded
    assert_return_code(params->return_value, 0);

    amxc_llist_delete(&intercepted_calls, llist_it_amxb_add_call_params_delete);
}

static uint32_t get_index_from_add_return_data(const amxc_var_t* const return_data) {
    const amxc_llist_t* llist_return_data = amxc_var_constcast(amxc_llist_t, return_data);
    assert_non_null(llist_return_data);
    assert_return_code(amxc_llist_size(llist_return_data), 1);
    amxc_llist_it_t* llist_it_first_entry = amxc_llist_get_at(llist_return_data,
                                                              0);
    const amxc_var_t* added_entry = amxc_var_from_llist_it(llist_it_first_entry);

    const amxc_var_t* index = amxc_var_get_path(added_entry, "index", AMXC_VAR_FLAG_DEFAULT);
    assert_non_null(index);
    assert_return_code(amxc_var_type_of(index), AMXC_VAR_ID_UINT32);

    return amxc_var_constcast(uint32_t, index);
}

static void create_removed_event_data(amxc_var_t** var,
                                      uint32_t index,
                                      const char* object) {
    assert_return_code(amxc_var_new(var), 0);
    assert_return_code(amxc_var_set_type(*var, AMXC_VAR_ID_HTABLE), 0);
    amxc_var_t* index_var = amxc_var_add_key(uint32_t,
                                             *var,
                                             "index",
                                             index);
    assert_non_null(index_var);

    amxc_var_t* object_var = amxc_var_add_key(cstring_t,
                                              *var,
                                              "object",
                                              object);
    assert_non_null(object_var);

    amxc_var_t* notification_var = amxc_var_add_key(cstring_t,
                                                    *var,
                                                    "notification",
                                                    "dm:instance-removed");
    assert_non_null(notification_var);
}

void test_if_ipv4_forwarding_gets_deleted_after_netdev_remove_event(UNUSED void** state) {
    amxb_add_interceptor_clear();
    amxb_del_interceptor_clear();

    const char netdev_object[] = "NetDev.Link.1.IPv4Route.";
    const uint32_t netdev_index = 555;
    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_index,
                           netdev_object,
                           "80.80.80.81",
                           "111.222.111.222",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    amxc_llist_t* add_intercepted_calls;
    amxb_add_interceptor_get_intercepted_calls(&add_intercepted_calls);
    assert_non_null(add_intercepted_calls);
    assert_int_equal(amxc_llist_size(add_intercepted_calls), 1);

    amxc_llist_it_t* add_call_it = amxc_llist_get_first(add_intercepted_calls);
    amxb_add_call_params_t* add_params = amxc_container_of(add_call_it, amxb_add_call_params_t, it);
    const uint32_t created_route_index = get_index_from_add_return_data(add_params->ret);

    amxc_llist_delete(&add_intercepted_calls, llist_it_amxb_add_call_params_delete);

    // event: removed
    void* event_removed_priv = get_priv_data_from_ipv4_route_added_subscription();
    assert_non_null(event_removed_priv);

    amxc_var_t* event_removed_data;
    create_removed_event_data(&event_removed_data,
                              netdev_index,
                              netdev_object);

    callback_netdev_link_ipv4_route_removed_event(NULL,
                                                  event_removed_data,
                                                  event_removed_priv);
    amxc_var_delete(&event_removed_data);

    amxc_llist_t* del_intercepted_calls;
    amxb_del_interceptor_get_intercepted_calls(&del_intercepted_calls);
    assert_non_null(del_intercepted_calls);
    assert_int_equal(amxc_llist_size(del_intercepted_calls), 1);

    amxc_llist_it_t* del_call_it = amxc_llist_get_first(del_intercepted_calls);
    amxb_del_call_params_t* del_params = amxc_container_of(del_call_it, amxb_del_call_params_t, it);
    assert_string_equal(del_params->object, "Routing.Router.main.IPv4Forwarding");
    assert_return_code(del_params->return_value, 0);

    const uint32_t deleted_route_index = del_params->index;
    assert_true(created_route_index == deleted_route_index);

    amxc_llist_delete(&del_intercepted_calls, llist_it_amxb_del_call_params_delete);
}

static uint32_t get_added_instance_index() {
    // Assumption: only one amxb_add has been intercepted
    amxc_llist_t* add_intercepted_calls;
    amxb_add_interceptor_get_intercepted_calls(&add_intercepted_calls);
    assert_non_null(add_intercepted_calls);
    assert_int_equal(amxc_llist_size(add_intercepted_calls), 1);

    amxc_llist_it_t* add_call_it = amxc_llist_get_first(add_intercepted_calls);
    amxb_add_call_params_t* add_params = amxc_container_of(add_call_it, amxb_add_call_params_t, it);
    const uint32_t index = get_index_from_add_return_data(add_params->ret);

    amxc_llist_delete(&add_intercepted_calls, llist_it_amxb_add_call_params_delete);

    return index;
}

static uint32_t trigger_ipv4_route_removed_cb_and_get_destroyed_instance_index(uint32_t index,
                                                                               const char* netdev_object) {
    void* event_removed_priv = get_priv_data_from_ipv4_route_added_subscription();
    assert_non_null(event_removed_priv);

    amxc_var_t* event_removed_data;
    create_removed_event_data(&event_removed_data,
                              index,
                              netdev_object);

    callback_netdev_link_ipv4_route_removed_event(NULL,
                                                  event_removed_data,
                                                  event_removed_priv);
    amxc_var_delete(&event_removed_data);

    amxc_llist_t* del_intercepted_calls;
    amxb_del_interceptor_get_intercepted_calls(&del_intercepted_calls);
    assert_non_null(del_intercepted_calls);
    assert_int_equal(amxc_llist_size(del_intercepted_calls), 1);

    amxc_llist_it_t* del_call_it = amxc_llist_get_first(del_intercepted_calls);
    amxb_del_call_params_t* del_params = amxc_container_of(del_call_it, amxb_del_call_params_t, it);
    assert_string_equal(del_params->object, "Routing.Router.main.IPv4Forwarding");
    assert_return_code(del_params->return_value, 0);

    const uint32_t deleted_route_index = del_params->index;

    amxc_llist_delete(&del_intercepted_calls, llist_it_amxb_del_call_params_delete);

    return deleted_route_index;
}

void test_netdev_route_event_mapping_add_two_remove_first(UNUSED void** state) {
    amxb_add_interceptor_clear();
    amxb_del_interceptor_clear();

    const char netdev_object[] = "NetDev.Link.1.IPv4Route.";
    const uint32_t netdev_first_event_index = 555;
    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_first_event_index,
                           netdev_object,
                           "80.80.80.81",
                           "111.222.111.222",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    const uint32_t first_ipv4_forwarding_index = get_added_instance_index();

    const uint32_t netdev_second_event_index = 789;
    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_second_event_index,
                           netdev_object,
                           "80.80.80.82",
                           "111.222.111.223",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    const uint32_t second_ipv4_forwarding_index = get_added_instance_index();

    const uint32_t destroyed_index = trigger_ipv4_route_removed_cb_and_get_destroyed_instance_index(netdev_first_event_index,
                                                                                                    netdev_object);

    assert_int_equal(destroyed_index, first_ipv4_forwarding_index);
    assert_int_not_equal(destroyed_index, second_ipv4_forwarding_index);
}

static void get_index_and_object_from_add_return_data(const amxc_var_t* const return_data, uint32_t* index, char** object) {
    const amxc_llist_t* llist_return_data = amxc_var_constcast(amxc_llist_t, return_data);
    assert_non_null(llist_return_data);
    assert_return_code(amxc_llist_size(llist_return_data), 1);
    amxc_llist_it_t* llist_it_first_entry = amxc_llist_get_at(llist_return_data,
                                                              0);
    const amxc_var_t* added_entry = amxc_var_from_llist_it(llist_it_first_entry);

    if(index != NULL) {
        const amxc_var_t* index_var = amxc_var_get_path(added_entry, "index", AMXC_VAR_FLAG_DEFAULT);
        assert_non_null(index_var);
        assert_return_code(amxc_var_type_of(index_var), AMXC_VAR_ID_UINT32);
        *index = amxc_var_constcast(uint32_t, index_var);
    }

    if(object != NULL) {
        const amxc_var_t* object_var = amxc_var_get_path(added_entry, "object", AMXC_VAR_FLAG_DEFAULT);
        assert_non_null(object_var);
        assert_return_code(amxc_var_type_of(object_var), AMXC_VAR_ID_UINT32);
        *object = amxc_var_dyncast(cstring_t, object_var);
    }
}

static void get_expected_added_instance_index_and_objects(size_t expected_nr, uint32_t* index, char** object) {
    amxc_llist_t* add_intercepted_calls;
    amxb_add_interceptor_get_intercepted_calls(&add_intercepted_calls);
    assert_non_null(add_intercepted_calls);

    const size_t nr_intercepted_calls = amxc_llist_size(add_intercepted_calls);
    assert_int_equal(nr_intercepted_calls, expected_nr);

    if(expected_nr == 0) {
        goto exit;
    }

    amxc_llist_it_t* add_call_it = amxc_llist_get_first(add_intercepted_calls);
    for(size_t idx = 0; idx < nr_intercepted_calls; ++idx) {
        amxb_add_call_params_t* add_params = amxc_container_of(add_call_it, amxb_add_call_params_t, it);
        get_index_and_object_from_add_return_data(add_params->ret,
                                                  &index[idx],
                                                  &object[idx]);
    }

exit:
    amxc_llist_delete(&add_intercepted_calls, llist_it_amxb_add_call_params_delete);
}


void test_netdev_route_event_mapping_add_two_with_same_index_and_object(UNUSED void** state) {
    amxb_add_interceptor_clear();
    amxb_del_interceptor_clear();

    const char netdev_event_object[] = "NetDev.Link.1.IPv4Route.";
    const uint32_t netdev_event_index = 555;
    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_event_index,
                           netdev_event_object,
                           "80.80.80.81",
                           "111.222.111.222",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    // Ensure one object has been added
    get_expected_added_instance_index_and_objects(1, NULL, NULL);

    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_event_index,
                           netdev_event_object,
                           "80.80.80.82",
                           "111.222.111.223",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    // Since the originator object already was mapped, triggering it again shouldn't have triggered adding an instance
    get_expected_added_instance_index_and_objects(0, NULL, NULL);
}

void test_netdev_route_event_mapping_add_two_with_same_index_and_different_object(UNUSED void** state) {
    amxb_add_interceptor_clear();
    amxb_del_interceptor_clear();

    const char netdev_first_event_object[] = "NetDev.Link.1.IPv4Route.";
    const uint32_t netdev_first_event_index = 555;
    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_first_event_index,
                           netdev_first_event_object,
                           "80.80.80.81",
                           "111.222.111.222",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    // Ensure one object has been added
    uint32_t first_added_instance_index;
    get_expected_added_instance_index_and_objects(1, &first_added_instance_index, NULL);

    const char netdev_second_event_object[] = "NetDev.Link.2.IPv4Route.";
    const uint32_t netdev_second_event_index = netdev_first_event_index;
    assert_return_code(trigger_netdev_link_ipv4_route_callback(
                           netdev_second_event_index,
                           netdev_second_event_object,
                           "80.80.80.82",
                           "111.222.111.223",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    // Since the object is different, a second instance should've been added after triggering
    // the event.
    uint32_t second_added_instance_index;
    get_expected_added_instance_index_and_objects(1, &second_added_instance_index, NULL);

    assert_int_not_equal(first_added_instance_index, second_added_instance_index);
}

static void* get_priv_data_from_ipv6_route_added_subscription() {
    amxc_llist_t* subscriptions_made = mock_subscriptions_get_subscription_entries();

    amxc_llist_for_each(it, subscriptions_made) {
        amxp_slot_fn_t cb = mock_subscriptions_entry_it_get_slot_cb(it);

        if(cb != &callback_netdev_link_ipv6_route_added_event) {
            continue;
        }

        return mock_subscription_entry_it_get_priv(it);
    }

    return NULL;
}

static int trigger_netdev_link_ipv6_route_callback(uint32_t index,
                                                   const char* object,
                                                   const char* destination,
                                                   const char* gateway,
                                                   uint8_t bitlength,
                                                   uint32_t priority,
                                                   const char* table,
                                                   const char* protocol) {
    void* event_priv = get_priv_data_from_ipv6_route_added_subscription();
    assert_non_null(event_priv);

    amxc_var_t* event_data;
    int return_code = create_netdev_link_ipv6_route_added_data(
        &event_data,
        index,
        object,
        destination,
        gateway,
        bitlength,
        priority,
        table,
        protocol);

    callback_netdev_link_ipv6_route_added_event(NULL,
                                                event_data,
                                                event_priv);

    amxc_var_delete(&event_data);

    return return_code;
}

void test_if_ipv6_forwarding_gets_added_after_netdev_added_event(UNUSED void** state) {
    // It is important to clear all interceptors before executing the event cb
    amxb_add_interceptor_clear();

    assert_return_code(trigger_netdev_link_ipv6_route_callback(
                           1,
                           "NetDev.Link.1.IPv6Route.",
                           "192.168.0.1",
                           "192.168.1.100",
                           24,
                           -1,
                           "main",
                           "boot"), 0);

    char* added_instance_object;
    // Ensures only one call was intercepted
    get_expected_added_instance_index_and_objects(1, NULL, &added_instance_object);

    assert_true(strcmp(added_instance_object, "Routing.Router.main.IPv6Forwarding.cpe-IPv6Forwarding-1.") == 0);
    free(added_instance_object);
}

void test_if_ipv6_forwarding_gets_deleted_after_netdev_remove_event(UNUSED void** state) {
    amxb_add_interceptor_clear();
    amxb_del_interceptor_clear();

    const char netdev_object[] = "NetDev.Link.1.IPv6Route.";
    const uint32_t netdev_index = 555;
    assert_return_code(trigger_netdev_link_ipv6_route_callback(
                           netdev_index,
                           netdev_object,
                           "feee::::",
                           "",
                           0,
                           -1,
                           "main",
                           "boot"), 0);

    amxc_llist_t* add_intercepted_calls;
    amxb_add_interceptor_get_intercepted_calls(&add_intercepted_calls);
    assert_non_null(add_intercepted_calls);
    assert_int_equal(amxc_llist_size(add_intercepted_calls), 1);

    amxc_llist_it_t* add_call_it = amxc_llist_get_first(add_intercepted_calls);
    amxb_add_call_params_t* add_params = amxc_container_of(add_call_it, amxb_add_call_params_t, it);
    const uint32_t created_route_index = get_index_from_add_return_data(add_params->ret);

    amxc_llist_delete(&add_intercepted_calls, llist_it_amxb_add_call_params_delete);

    // event: removed
    void* event_removed_priv = get_priv_data_from_ipv6_route_added_subscription();
    assert_non_null(event_removed_priv);

    amxc_var_t* event_removed_data;
    create_removed_event_data(&event_removed_data,
                              netdev_index,
                              netdev_object);

    callback_netdev_link_ipv6_route_removed_event(NULL,
                                                  event_removed_data,
                                                  event_removed_priv);
    amxc_var_delete(&event_removed_data);

    amxc_llist_t* del_intercepted_calls;
    amxb_del_interceptor_get_intercepted_calls(&del_intercepted_calls);
    assert_non_null(del_intercepted_calls);
    assert_int_equal(amxc_llist_size(del_intercepted_calls), 1);

    amxc_llist_it_t* del_call_it = amxc_llist_get_first(del_intercepted_calls);
    amxb_del_call_params_t* del_params = amxc_container_of(del_call_it, amxb_del_call_params_t, it);
    assert_string_equal(del_params->object, "Routing.Router.main.IPv6Forwarding");
    assert_return_code(del_params->return_value, 0);

    const uint32_t deleted_route_index = del_params->index;
    assert_true(created_route_index == deleted_route_index);

    amxc_llist_delete(&del_intercepted_calls, llist_it_amxb_del_call_params_delete);
}

