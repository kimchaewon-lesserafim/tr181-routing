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
#include "ipv4_routes.h"

#include <debug/sahtrace.h>

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static rmi_return_code_t bitlength_to_subnetmask(char* buffer, size_t size, uint8_t bit_length) {
    const uint8_t num_zeroes = 32 - bit_length;
    const uint32_t mask = 0xFFFFFFFF << num_zeroes;

    const size_t num_bytes = 4;
    for(int idx = num_bytes - 1; idx >= 0; --idx) {
        uint8_t mask_byte = (mask >> (idx * 8)) & 0xFF;
        const char* mask_substr = (idx == 0) ? "%u" : "%u.";
        int return_value = snprintf(buffer, size, mask_substr, mask_byte);
        if((return_value < 0) || ((size_t) return_value > size)) {
            return rmi_error;
        }
        buffer += return_value;

        if(size < (size_t) return_value) {
            return rmi_error;
        }
        size -= return_value;
    }

    return rmi_ok;
}

rmi_return_code_t ipv4_routes_add_route(ipv4_routes_t* self,
                                        data_model_interface_t* data_model_interface,
                                        const amxc_var_t* const data) {
    /* dumped data from netdev:
       {
        index = 2,
        keys = {
        },
        name = "2",
        notification = "dm:instance-added",
        object = "NetDev.Link.3.IPv4Route.",
        parameters = {
            AdvMSS = 0,
            Dst = "",
            DstLen = 0,
            Gateway = "",
            HopLimit = 0,
            MTU = 0,
            PrefSrc = "",
            Priority = 0,
            Protocol = "boot",
            Scope = "global",
            Table = "main",
            Type = "unicast"
        },
        path = "NetDev.Link.3.IPv4Route."
       }
     */

    // TODO: first phase implementation discards table information (i.e. assumption is that all routes
    //       come from the main routing table). This must be correctly implemented later.
    const char base_object[] = "Routing.Router.main.IPv4Forwarding";
    amxc_var_t* destination_ip;
    amxc_var_t* default_gateway;
    amxc_var_t* destination_bit_length;
    uint8_t bit_length;
    char subnetmask[15];
    amxc_var_t* forwarding_metric;
    amxc_var_t* protocol_var;
    char* protocol;
    bool is_static_route;
    int return_value;
    rmi_return_code_t rmi_result;

    // Fill in IPv4 Forwarding specific data in variant
    amxc_var_t ipv4_forwarding_data;
    int result = amxc_var_init(&ipv4_forwarding_data);
    assert(result == 0);
    result = amxc_var_set_type(&ipv4_forwarding_data, AMXC_VAR_ID_HTABLE);
    assert(result == 0);

    // Destination IP Address
    destination_ip = amxc_var_get_path(data,
                                       "parameters.Dst",
                                       AMXC_VAR_FLAG_DEFAULT);
    REL_FRIENDLY_ASSERT((destination_ip != NULL),
                        "Destination IP address not available in NetDev data",
                        error_exit);
    result = amxc_var_set_key(&ipv4_forwarding_data,
                              "DestIPAddress",
                              destination_ip,
                              AMXC_VAR_FLAG_DEFAULT);
    assert(result == 0);

    // Default Gateway
    default_gateway = amxc_var_get_path(data,
                                        "parameters.Gateway",
                                        AMXC_VAR_FLAG_DEFAULT);
    REL_FRIENDLY_ASSERT((default_gateway != NULL),
                        "Default gateway not available in NetDev data",
                        error_exit);
    result = amxc_var_set_key(&ipv4_forwarding_data,
                              "GatewayIPAddress",
                              default_gateway,
                              AMXC_VAR_FLAG_DEFAULT);
    assert(result == 0);

    // Subnetmask
    destination_bit_length = amxc_var_get_path(data,
                                               "parameters.DstLen",
                                               AMXC_VAR_FLAG_DEFAULT);
    REL_FRIENDLY_ASSERT((default_gateway != NULL),
                        "Destination length not available in NetDev data",
                        error_exit);
    REL_FRIENDLY_ASSERT((amxc_var_type_of(destination_bit_length) == AMXC_VAR_ID_UINT8),
                        "Destination length has incorrect type in NetDev data",
                        error_exit);

    bit_length = amxc_var_constcast(uint8_t, destination_bit_length);
    rmi_result = bitlength_to_subnetmask(subnetmask, sizeof(subnetmask), bit_length);
    assert(rmi_result == rmi_ok);

    amxc_var_add_key(cstring_t,
                     &ipv4_forwarding_data,
                     "DestSubnetMask",
                     subnetmask);

    // Forwarding metric (Supposedly 'Priority' in NetDev data)
    // TODO: Isn't forwarding metric something OSPF specific? I.e. if protocol != OSPF -> value = -1?
    forwarding_metric = amxc_var_get_path(data,
                                          "parameters.Priority",
                                          AMXC_VAR_FLAG_DEFAULT);
    REL_FRIENDLY_ASSERT((forwarding_metric != NULL),
                        "Priority not available in NetDev data",
                        error_exit);
    result = amxc_var_set_key(&ipv4_forwarding_data,
                              "ForwardingMetric",
                              forwarding_metric,
                              AMXC_VAR_FLAG_DEFAULT);
    assert(result == 0);

    // StaticRoute
    protocol_var = amxc_var_get_path(data,
                                     "parameters.Protocol",
                                     AMXC_VAR_FLAG_DEFAULT);
    REL_FRIENDLY_ASSERT((protocol_var != NULL),
                        "Protocol not available in NetDev data",
                        error_exit);
    REL_FRIENDLY_ASSERT((amxc_var_type_of(protocol_var) == AMXC_VAR_ID_CSTRING),
                        "Protocol has incorrect type in NetDev data",
                        error_exit);

    protocol = amxc_var_dyncast(cstring_t, protocol_var);
    assert(protocol != NULL);

    is_static_route = (strcmp(protocol, "static") == 0);
    free(protocol);
    amxc_var_add_key(bool,
                     &ipv4_forwarding_data,
                     "StaticRoute",
                     is_static_route);


    return_value = route_event_manager_netdev_route_event_add(&(self->route_event_manager),
                                                              data_model_interface,
                                                              base_object,
                                                              data,
                                                              &ipv4_forwarding_data);

    amxc_var_clean(&ipv4_forwarding_data);

    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to add IPv4Forwarding instance to Router");
        return rmi_error;
    }

    SAH_TRACEZ_INFO(ME, "Added route to ipv4_routes object");
    return rmi_ok;

error_exit:
    amxc_var_clean(&ipv4_forwarding_data);

    return rmi_error;
}

rmi_return_code_t ipv4_routes_remove_route(ipv4_routes_t* self,
                                           data_model_interface_t* data_model_interface,
                                           const amxc_var_t* const data) {
    int return_value = route_event_manager_netdev_route_event_remove(&(self->route_event_manager),
                                                                     data_model_interface,
                                                                     data);
    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to remove IPv4Forwarding instance");
        return rmi_error;
    }

    return rmi_ok;
}

rmi_return_code_t ipv4_routes_constructor(ipv4_routes_t* self, amxb_bus_ctx_t* context) {
    SAH_TRACEZ_INFO(ME, "Constructing ipv4_routes object");

    int return_code = route_event_manager_constructor(&(self->route_event_manager),
                                                      context);

    if(return_code != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to construct ipv4_routes object");
        return rmi_error;
    }

    SAH_TRACEZ_INFO(ME, "Constructed ipv4_routes object");
    return rmi_ok;
}

rmi_return_code_t ipv4_routes_constructor_new(ipv4_routes_t** self, amxb_bus_ctx_t* context) {
    rmi_return_code_t return_value = rmi_ok;
    *self = NULL;

    ipv4_routes_t* allocated_routes_object = (ipv4_routes_t*) malloc(sizeof(ipv4_routes_t));
    if(allocated_routes_object == NULL) {
        SAH_TRACEZ_ERROR(ME, "Failed to allocate IPv4 Routes object");
        goto error_exit;
    }

    return_value = ipv4_routes_constructor(allocated_routes_object, context);
    if(return_value != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to construct IPv4 Routes object");
        goto clean_up_on_error_1;
    }

    *self = allocated_routes_object;
    return rmi_ok;

clean_up_on_error_1:
    free(allocated_routes_object);
error_exit:
    return rmi_error;
}

rmi_return_code_t ipv4_routes_destructor(ipv4_routes_t* self) {
    rmi_return_code_t return_code = route_event_manager_destructor(&(self->route_event_manager));
    if(return_code != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to properly destruct route_event_manager part of ipv4_routes object");
    }

    return rmi_ok;
}

rmi_return_code_t ipv4_routes_destructor_delete(ipv4_routes_t** self) {
    if(ipv4_routes_destructor(*self) != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to destruct IPv4 Routes object");
        return rmi_error;
    }

    free(*self);
    *self = NULL;
    return rmi_ok;
}

