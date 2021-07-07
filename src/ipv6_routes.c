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

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "common.h"
#include "ipv6_routes.h"

#include <debug/sahtrace.h>

#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static int amxc_var_link_key_to_key(const amxc_var_t* const input_var,
                                    const char* input_key,
                                    amxc_var_t* output_var,
                                    const char* output_key) {
    int result;
    amxc_var_t* input_key_link = amxc_var_get_path(input_var,
                                                   input_key,
                                                   AMXC_VAR_FLAG_DEFAULT);
    if(input_key_link == NULL) {
        assert(input_key_link != NULL);
        return (int) rmi_error;
    }

    result = amxc_var_set_key(output_var,
                              output_key,
                              input_key_link,
                              AMXC_VAR_FLAG_COPY);
    assert(result == 0);
    return (int) rmi_ok;
}

static int netdev_parameters_to_forwarding_data(const amxc_var_t* const netdev_parameters,
                                                amxc_var_t* forwarding_data) {
    const char static_enum[] = "static";
    const char* origin;
    amxc_var_t* protocol_var;
    const char* protocol;

    int return_value = amxc_var_init(forwarding_data);
    assert(return_value == 0);
    return_value = amxc_var_set_type(forwarding_data, AMXC_VAR_ID_HTABLE);
    assert(return_value == 0);

    // DestIPPrefix
    int result = amxc_var_link_key_to_key(netdev_parameters,
                                          "Dst",
                                          forwarding_data,
                                          "DestIPPrefix");
    when_failed(result, error_exit);

    // Next Hop
    // A next-hop IP is the IPv6 address of an adjacent router or device with layer-2 connectivity to the managed device.

    // Origin
    protocol_var = amxc_var_get_path(netdev_parameters,
                                     "Protocol",
                                     AMXC_VAR_FLAG_DEFAULT);
    assert(protocol_var != NULL);
    assert(amxc_var_type_of(protocol_var) == AMXC_VAR_ID_CSTRING);
    protocol = amxc_var_constcast(cstring_t, protocol_var);
    assert(protocol != NULL);

    // ForwardingMetric
    result = amxc_var_link_key_to_key(netdev_parameters,
                                      "Priority",
                                      forwarding_data,
                                      "ForwardingMetric");
    when_failed(result, error_exit);

    // From NetDev IPv6Route:
    // string Protocol; // redirect kernel boot static | user defined from NetDev.ConversionTable.Protocol
    if(strncmp(protocol, static_enum, sizeof(static_enum)) == 0) {
        origin = "Static";
    } else {
        origin = "Static";
    }

    amxc_var_add_key(cstring_t,
                     forwarding_data,
                     "Origin",
                     origin);

    return (int) rmi_ok;

error_exit:
    amxc_var_clean(forwarding_data);
    return (int) rmi_error;
}


int ipv6_routes_add_route(ipv6_routes_t* self,
                          data_model_interface_t* data_model_interface,
                          const amxc_var_t* const data) {
    const char base_object[] = "Routing.Router.main.IPv6Forwarding";
    int return_value;

    amxc_var_t ipv6_forwarding_data;

    amxc_var_t* netdev_parameters = amxc_var_get_path(data,
                                                      "parameters",
                                                      AMXC_VAR_FLAG_DEFAULT);
    REL_FRIENDLY_ASSERT((netdev_parameters != NULL),
                        "parameters not available in NetDev data",
                        error_exit);

    return_value = netdev_parameters_to_forwarding_data(netdev_parameters,
                                                        &ipv6_forwarding_data);
    REL_FRIENDLY_ASSERT((return_value == (int) rmi_ok),
                        "Failed to construct forwarding data",
                        error_exit);

    return_value = route_event_manager_netdev_route_event_add(&(self->route_event_manager),
                                                              data_model_interface,
                                                              base_object,
                                                              data,
                                                              &ipv6_forwarding_data);

    amxc_var_clean(&ipv6_forwarding_data);

    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to add IPv6Forwarding instance to Router");
        return (int) rmi_error;
    }

    SAH_TRACEZ_INFO(ME, "Added route to ipv6_routes object");
    return (int) rmi_ok;

error_exit:

    return (int) rmi_error;
}

int ipv6_routes_remove_route(ipv6_routes_t* self,
                             data_model_interface_t* data_model_interface,
                             const amxc_var_t* const data) {
    int return_value = route_event_manager_netdev_route_event_remove(&(self->route_event_manager),
                                                                     data_model_interface,
                                                                     data);
    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to remove IPv6Forwarding instance");
        return (int) rmi_error;
    }

    return (int) rmi_ok;
}

int ipv6_routes_initial_route_population(ipv6_routes_t* self,
                                         data_model_interface_t* data_model_interface) {
    int return_value;
    uint32_t* link_indexes;
    const int nr_link_indexes = data_model_interface_get_object_instance_indexes(data_model_interface,
                                                                                 "NetDev.Link.",
                                                                                 &link_indexes);
    if(nr_link_indexes < 0) {
        return (int) rmi_error;
    }

    for(size_t link_idx = 0; link_idx < (size_t) nr_link_indexes; ++link_idx) {
        char link_object[2048];
        return_value = snprintf(link_object, sizeof(link_object), "NetDev.Link.%u.IPv6Route.",
                                link_indexes[link_idx]);
        assert((return_value > 0) && ((size_t) return_value < sizeof(link_object)));
        SAH_TRACEZ_INFO(ME, "Investigating link instance: %s", link_object);

        uint32_t* ipv6_route_indexes;
        const int route_indexes_count = data_model_interface_get_object_instance_indexes(data_model_interface,
                                                                                         link_object,
                                                                                         &ipv6_route_indexes);
        if(route_indexes_count < 0) {
            continue; // This link failed to produce routes, try next one
        }

        for(size_t route_idx = 0; route_idx < (size_t) route_indexes_count; ++route_idx) {
            char route_object[2048];
            return_value = snprintf(route_object,
                                    sizeof(route_object),
                                    "NetDev.Link.%u.IPv6Route.%u.",
                                    link_indexes[link_idx],
                                    ipv6_route_indexes[route_idx]);
            assert((return_value >= 0) && ((size_t) return_value < sizeof(route_object)));
            SAH_TRACEZ_INFO(ME, "Investigating route instance: %s", route_object);

            amxc_var_t forwarding_instance_data;
            amxc_var_t netdev_parameters;
            return_value = data_model_interface_get_instance_data(data_model_interface,
                                                                  route_object,
                                                                  &netdev_parameters);
            if(return_value != (int) rmi_ok) {
                // exit
                SAH_TRACEZ_ERROR(ME, "Failed to retrieve instance data from route instance");
                continue;
            }

            return_value = netdev_parameters_to_forwarding_data(&netdev_parameters,
                                                                &forwarding_instance_data);
            amxc_var_clean(&netdev_parameters);


            return_value = route_event_manager_add_forwarding_instance(&(self->route_event_manager),
                                                                       data_model_interface,
                                                                       "Routing.Router.main.IPv6Forwarding",
                                                                       route_object,
                                                                       &forwarding_instance_data);
            if(return_value != (int) rmi_ok) {
                SAH_TRACEZ_ERROR(ME, "Failed to add forwarding instance");
            }

            amxc_var_clean(&forwarding_instance_data);
        }

        free(ipv6_route_indexes);
    }

    free(link_indexes);

    return (int) rmi_ok;
}

rmi_return_code_t ipv6_routes_constructor(ipv6_routes_t* self, amxb_bus_ctx_t* context) {
    rmi_return_code_t return_code = rmi_error;

    SAH_TRACEZ_INFO(ME, "Constructing ipv6_routes object");

    return_code = route_event_manager_constructor(&(self->route_event_manager),
                                                  context);

    if(return_code != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to construct ipv6_routes object");
        return rmi_error;
    }

    SAH_TRACEZ_INFO(ME, "Constructed ipv6_routes object");
    return rmi_ok;
}

rmi_return_code_t ipv6_routes_constructor_new(ipv6_routes_t** self, amxb_bus_ctx_t* context) {
    rmi_return_code_t return_value;
    *self = NULL;

    ipv6_routes_t* allocated_routes_object = (ipv6_routes_t*) malloc(sizeof(ipv6_routes_t));
    if(allocated_routes_object == NULL) {
        SAH_TRACEZ_ERROR(ME, "Failed to allocate IPv6 Routes object");
        goto error_exit;
    }

    return_value = ipv6_routes_constructor(allocated_routes_object, context);
    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to construct IPv6 Routes object");
        goto clean_up_on_error_1;
    }

    *self = allocated_routes_object;
    return rmi_ok;

clean_up_on_error_1:
    free(allocated_routes_object);
error_exit:
    return rmi_error;
}

rmi_return_code_t ipv6_routes_destructor(ipv6_routes_t* self) {
    rmi_return_code_t return_code = route_event_manager_destructor(&(self->route_event_manager));
    if(return_code != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to properly destruct route_event_manager part of ipv6_routes object");
    }

    return rmi_ok;
}

rmi_return_code_t ipv6_routes_destructor_delete(ipv6_routes_t** self) {
    if(ipv6_routes_destructor(*self) != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to destruct IPv6 Routes object");
        return rmi_error;
    }

    free(*self);
    *self = NULL;
    return rmi_ok;
}

