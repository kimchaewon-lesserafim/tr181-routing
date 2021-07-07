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
#include "test_netdev_event_data.h"

#include <amxc/amxc_macros.h>

#include <stdint.h>
#include <stdio.h>

int create_netdev_link_ipv4_route_added_data(amxc_var_t** data,
                                             uint32_t index,
                                             const char* object,
                                             const char* destination,
                                             const char* gateway,
                                             uint8_t bitlength,
                                             uint32_t priority,
                                             const char* table,
                                             const char* protocol) {
    int result = amxc_var_new(data);
    when_failed(result, error_exit);
    result = amxc_var_set_type(*data, AMXC_VAR_ID_HTABLE);
    when_failed(result, error_exit);

    // index
    amxc_var_t* index_var = amxc_var_add_new_key(*data,
                                                 "index");
    when_null(index_var, clean_up_on_error_1);
    result = amxc_var_set(uint32_t, index_var, index);
    when_failed(result, clean_up_on_error_1);

    // name
    amxc_var_t* name_var = amxc_var_add_new_key(*data,
                                                "name");
    when_null(name_var, clean_up_on_error_1);
    char name[32];
    result = snprintf(name, sizeof(name), "%u", index);
    if((result < 0) || ((size_t) result > sizeof(name))) {
        goto clean_up_on_error_1;
    }
    result = amxc_var_set(cstring_t, name_var, name);
    when_failed(result, clean_up_on_error_1);

    // notification
    amxc_var_t* notification_var = amxc_var_add_new_key(*data,
                                                        "notification");
    when_null(notification_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, notification_var, "dm:instance-added");
    when_failed(result, clean_up_on_error_1);


    // object
    amxc_var_t* object_var = amxc_var_add_new_key(*data,
                                                  "object");
    when_null(object_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, object_var, object);
    when_failed(result, clean_up_on_error_1);

    // path -> TODO: always the same as object?
    amxc_var_t* path_var = amxc_var_add_new_key(*data,
                                                "path");
    when_null(path_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, path_var, object);
    when_failed(result, clean_up_on_error_1);

    // parameters (htable)
    amxc_var_t* parameters_var = amxc_var_add_new_key(*data,
                                                      "parameters");
    when_null(parameters_var, clean_up_on_error_1);
    result = amxc_var_set_type(parameters_var, AMXC_VAR_ID_HTABLE);
    when_failed(result, clean_up_on_error_1);

    // parameters.Dst
    amxc_var_t* dst_var = amxc_var_add_new_key(parameters_var,
                                               "Dst");
    when_null(dst_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, dst_var, destination);
    when_failed(result, clean_up_on_error_1);

    // parameters.DstLen
    amxc_var_t* dst_len_var = amxc_var_add_new_key(parameters_var,
                                                   "DstLen");
    when_null(dst_len_var, clean_up_on_error_1);
    result = amxc_var_set(uint8_t, dst_len_var, bitlength);
    when_failed(result, clean_up_on_error_1);

    // parameters.Gateway
    amxc_var_t* gateway_var = amxc_var_add_new_key(parameters_var,
                                                   "Gateway");
    when_null(gateway_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, gateway_var, gateway);
    when_failed(result, clean_up_on_error_1);

    // parameters.Priority
    amxc_var_t* priority_var = amxc_var_add_new_key(parameters_var,
                                                    "Priority");
    when_null(dst_len_var, clean_up_on_error_1);
    result = amxc_var_set(int32_t, priority_var, priority);
    when_failed(result, clean_up_on_error_1);

    // parameters.Protocol
    amxc_var_t* protocol_var = amxc_var_add_new_key(parameters_var,
                                                    "Protocol");
    when_null(protocol_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, protocol_var, protocol);
    when_failed(result, clean_up_on_error_1);

    // parameters.Table
    amxc_var_t* table_var = amxc_var_add_new_key(parameters_var,
                                                 "Table");
    when_null(table_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, table_var, table);
    when_failed(result, clean_up_on_error_1);

    return 0;

clean_up_on_error_1:
    amxc_var_delete(data);
error_exit:
    return -1;
}

int create_netdev_link_ipv6_route_added_data(amxc_var_t** data,
                                             uint32_t index,
                                             const char* object,
                                             const char* destination,
                                             const char* gateway,
                                             uint8_t bitlength,
                                             uint32_t priority,
                                             const char* table,
                                             const char* protocol) {
    int result = amxc_var_new(data);
    when_failed(result, error_exit);
    result = amxc_var_set_type(*data, AMXC_VAR_ID_HTABLE);
    when_failed(result, error_exit);

    // index
    amxc_var_t* index_var = amxc_var_add_new_key(*data,
                                                 "index");
    when_null(index_var, clean_up_on_error_1);
    result = amxc_var_set(uint32_t, index_var, index);
    when_failed(result, clean_up_on_error_1);

    // name
    amxc_var_t* name_var = amxc_var_add_new_key(*data,
                                                "name");
    when_null(name_var, clean_up_on_error_1);
    char name[32];
    result = snprintf(name, sizeof(name), "%u", index);
    if((result < 0) || ((size_t) result > sizeof(name))) {
        goto clean_up_on_error_1;
    }
    result = amxc_var_set(cstring_t, name_var, name);
    when_failed(result, clean_up_on_error_1);

    // notification
    amxc_var_t* notification_var = amxc_var_add_new_key(*data,
                                                        "notification");
    when_null(notification_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, notification_var, "dm:instance-added");
    when_failed(result, clean_up_on_error_1);


    // object
    amxc_var_t* object_var = amxc_var_add_new_key(*data,
                                                  "object");
    when_null(object_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, object_var, object);
    when_failed(result, clean_up_on_error_1);

    // path -> TODO: always the same as object?
    amxc_var_t* path_var = amxc_var_add_new_key(*data,
                                                "path");
    when_null(path_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, path_var, object);
    when_failed(result, clean_up_on_error_1);

    // parameters (htable)
    amxc_var_t* parameters_var = amxc_var_add_new_key(*data,
                                                      "parameters");
    when_null(parameters_var, clean_up_on_error_1);
    result = amxc_var_set_type(parameters_var, AMXC_VAR_ID_HTABLE);
    when_failed(result, clean_up_on_error_1);

    // parameters.Dst
    amxc_var_t* dst_var = amxc_var_add_new_key(parameters_var,
                                               "Dst");
    when_null(dst_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, dst_var, destination);
    when_failed(result, clean_up_on_error_1);

    // parameters.DstLen
    amxc_var_t* dst_len_var = amxc_var_add_new_key(parameters_var,
                                                   "DstLen");
    when_null(dst_len_var, clean_up_on_error_1);
    result = amxc_var_set(uint8_t, dst_len_var, bitlength);
    when_failed(result, clean_up_on_error_1);

    // parameters.Gateway
    amxc_var_t* gateway_var = amxc_var_add_new_key(parameters_var,
                                                   "Gateway");
    when_null(gateway_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, gateway_var, gateway);
    when_failed(result, clean_up_on_error_1);

    // parameters.Priority
    amxc_var_t* priority_var = amxc_var_add_new_key(parameters_var,
                                                    "Priority");
    when_null(dst_len_var, clean_up_on_error_1);
    result = amxc_var_set(int32_t, priority_var, priority);
    when_failed(result, clean_up_on_error_1);

    // parameters.Protocol
    amxc_var_t* protocol_var = amxc_var_add_new_key(parameters_var,
                                                    "Protocol");
    when_null(protocol_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, protocol_var, protocol);
    when_failed(result, clean_up_on_error_1);

    // parameters.Table
    amxc_var_t* table_var = amxc_var_add_new_key(parameters_var,
                                                 "Table");
    when_null(table_var, clean_up_on_error_1);
    result = amxc_var_set(cstring_t, table_var, table);
    when_failed(result, clean_up_on_error_1);

    return 0;

clean_up_on_error_1:
    amxc_var_delete(data);
error_exit:
    return -1;
}
