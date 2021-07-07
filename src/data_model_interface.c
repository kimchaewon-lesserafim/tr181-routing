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
#include "data_model_interface.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define ROUTER_OBJECT_PATH "Routing.Router."

#define DEFAULT_TIME_OUT 5
#define MAX_LEVELS 10

static uint32_t get_index_from_add_return_data(const amxc_var_t* const return_data) {
    const amxc_llist_t* llist_return_data = NULL;
    amxc_llist_it_t* llist_it_first_entry = NULL;
    const amxc_var_t* added_entry = NULL;
    const amxc_var_t* index = NULL;

    llist_return_data = amxc_var_constcast(amxc_llist_t, return_data);
    assert(llist_return_data != NULL);
    assert(amxc_llist_size(llist_return_data) == 1 && "Assumption is that return_data only contains information about one object");
    llist_it_first_entry = amxc_llist_get_at(llist_return_data,
                                             0);
    added_entry = amxc_var_from_llist_it(llist_it_first_entry);

    index = amxc_var_get_path(added_entry, "index", AMXC_VAR_FLAG_DEFAULT);
    assert(index != NULL && "Expected 'index' field to be available");
    assert(amxc_var_type_of(index) == AMXC_VAR_ID_UINT32 && "Expected 'index' to be uint32_t type");

    return amxc_var_constcast(uint32_t, index);
}

rmi_return_code_t data_model_interface_add_ip_forwarding_instance(data_model_interface_t* self,
                                                                  const char* base_object,
                                                                  amxc_var_t* forwarding_instance_data,
                                                                  uint32_t* created_route_index) {
    int return_value = 0;
    amxc_var_t return_data;
    amxc_var_init(&return_data);

    *created_route_index = 0;

    assert(self->context != NULL);
    return_value = amxb_add(self->context,
                            base_object,
                            0,
                            NULL,
                            forwarding_instance_data,
                            &return_data,
                            DEFAULT_TIME_OUT);
    if(return_value != AMXB_STATUS_OK) {
        SAH_TRACEZ_ERROR(ME, "Failed to add new IP Forwarding instance to data model");
        return rmi_error;
    }

    // Added new IPv*Forwarding, extract index so we can correlate any NetDev route removed event
    // to our newly created IPv*Forwarding instance.
    *created_route_index = get_index_from_add_return_data(&return_data);

    SAH_TRACEZ_INFO(ME, "IP Forwarding instance added to data model");

    amxc_var_clean(&return_data);
    return rmi_ok;
}

rmi_return_code_t data_model_interface_remove_ip_forwarding_instance(data_model_interface_t* self,
                                                                     uint32_t forwarding_index,
                                                                     const char* base_object) {
    int return_value = amxb_del(self->context,
                                base_object,
                                forwarding_index,
                                NULL,
                                NULL,
                                DEFAULT_TIME_OUT);
    if(return_value != AMXB_STATUS_OK) {
        SAH_TRACEZ_ERROR(ME, "Failed to remove IP Forwarding instance from data model");
        return rmi_error;
    }

    return rmi_ok;
}

rmi_return_code_t data_model_interface_add_router(data_model_interface_t* self,
                                                  const char* name,
                                                  amxc_var_t* values,
                                                  uint32_t* router_index) {
    int result = 0;
    int return_value = 0;

    *router_index = 0;

    amxc_var_t return_data;
    result = amxc_var_init(&return_data);
    assert(result == 0);

    assert(self->context != NULL);
    return_value = amxb_add(self->context,      // amxb_bus_ctx_t* const bus_ctx,
                            ROUTER_OBJECT_PATH, // const char* object,
                            0,                  //uint32_t index,
                            name,               //const char* name,
                            values,             //amxc_var_t* values,
                            &return_data,       //amxc_var_t* ret,
                            DEFAULT_TIME_OUT);  //int timeout

    if(return_value != AMXB_STATUS_OK) {
        SAH_TRACEZ_ERROR(ME, "Could not add Router [%s] to Routing, error code: %d", name, return_value);
        return rmi_error;
    }

    *router_index = get_index_from_add_return_data(&return_data);
    SAH_TRACEZ_INFO(ME, "Added Router [%s] instance to datamodel with index %d", name, *router_index);

    amxc_var_clean(&return_data);
    return rmi_ok;
}

rmi_return_code_t data_model_interface_remove_router(data_model_interface_t* self,
                                                     uint32_t index) {
    int return_value = amxb_del(self->context,
                                ROUTER_OBJECT_PATH,
                                index,
                                NULL,
                                NULL,
                                DEFAULT_TIME_OUT);
    if(return_value != AMXB_STATUS_OK) {
        SAH_TRACEZ_ERROR(ME, "Failed to remove Router [index: %u] instance from data model", index);
        return rmi_error;
    }

    SAH_TRACEZ_INFO(ME, "Removed Router instance from datamodel with index %d", index);

    return rmi_ok;
}

rmi_return_code_t data_model_interface_get_instance_data(data_model_interface_t* self,
                                                         const char* object,
                                                         amxc_var_t* data) {
    int result = 0;
    amxc_var_t return_data;
    amxc_var_init(&return_data);
    const amxc_llist_t* llist_return_data = NULL;
    amxc_llist_it_t* llist_it_first_entry = NULL;
    const amxc_var_t* keyed_instance_data_var = NULL;
    const amxc_var_t* instance_data = NULL;

    result = amxb_get(self->context,
                      object,
                      MAX_LEVELS,
                      &return_data,
                      DEFAULT_TIME_OUT);

    if(result != 0) {
        return rmi_error;
    }

    llist_return_data = amxc_var_constcast(amxc_llist_t, &return_data);
    assert(llist_return_data != NULL);
    assert(amxc_llist_size(llist_return_data) == 1);
    llist_it_first_entry = amxc_llist_get_at(llist_return_data,
                                             0);
    keyed_instance_data_var = amxc_var_from_llist_it(llist_it_first_entry);
    instance_data = amxc_var_get_key(keyed_instance_data_var,
                                     object,
                                     AMXC_VAR_FLAG_DEFAULT);
    assert(instance_data != NULL);

    result = amxc_var_copy(data, instance_data);
    if(result != 0) {
        return rmi_error;
    }

    return rmi_ok;
}

int data_model_interface_get_object_instance_indexes(data_model_interface_t* self,
                                                     const char* object,
                                                     uint32_t** indexes) {
    int return_value = 0;
    size_t count = 0;
    amxc_var_t return_var;
    amxc_var_init(&return_var);
    const amxc_llist_t* llist_return_var = NULL;
    amxc_llist_it_t* llist_it_first_entry = NULL;
    const amxc_var_t* data = NULL;
    const amxc_var_t* instances_var = NULL;
    const amxc_llist_t* llist_instances = NULL;
    uint32_t* index_array = NULL;
    const amxc_var_t* index_var = NULL;

    assert(amxc_var_init(&return_var) == 0);
    return_value = amxb_describe(self->context,
                                 object,
                                 AMXB_FLAG_INSTANCES,
                                 &return_var,
                                 DEFAULT_TIME_OUT);
    if(return_value != AMXB_STATUS_OK) {
        return rmi_error;
    }

    llist_return_var = amxc_var_constcast(amxc_llist_t, &return_var);
    assert(llist_return_var != NULL);
    assert(amxc_llist_size(llist_return_var) == 1);
    llist_it_first_entry = amxc_llist_get_at(llist_return_var,
                                             0);
    data = amxc_var_from_llist_it(llist_it_first_entry);

    instances_var = amxc_var_get_path(data,
                                      "instances",
                                      AMXC_VAR_FLAG_DEFAULT);
    llist_instances = amxc_var_constcast(amxc_llist_t, instances_var);
    assert(llist_instances != NULL);

    const size_t number_of_indexes = amxc_llist_size(llist_instances);
    index_array = (uint32_t*) malloc(sizeof(uint32_t) * number_of_indexes);

    amxc_llist_for_each(it, llist_instances) {
        index_var = amxc_var_from_llist_it(it);
        assert(amxc_var_type_of(index_var) == AMXC_VAR_ID_CSTRING);
        index_array[count] = amxc_var_dyncast(uint32_t, index_var);
        count++;
    }
    *indexes = index_array;

    amxc_var_clean(&return_var);

    return number_of_indexes;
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

rmi_return_code_t data_model_interface_constructor(data_model_interface_t* self, amxo_parser_t* parser) {
    amxb_bus_ctx_t* context = resolve_context(parser);

    if(context == NULL) {
        SAH_TRACEZ_ERROR(ME, "Failed to retrieve bus context");
        goto error_exit;
    }

    self->context = context;

    return rmi_ok;

error_exit:
    self->context = NULL;

    return rmi_error;
}

rmi_return_code_t data_model_interface_destructor(data_model_interface_t* self) {
    self->context = NULL;

    return rmi_ok;
}
