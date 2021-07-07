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

#include "route_event_manager.h"
#include "common.h"

#include <debug/sahtrace.h>

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define DEFAULT_TIME_OUT 5

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif


static uint32_t get_index_from_add_return_data(const amxc_var_t* const return_data) {
    const amxc_var_t* index = amxc_var_get_path(return_data, "index", AMXC_VAR_FLAG_DEFAULT);
    assert(index != NULL && "Expected 'index' field to be available");
    assert(amxc_var_type_of(index) == AMXC_VAR_ID_UINT32 && "Expected 'index' to be uint32_t type");

    return amxc_var_constcast(uint32_t, index);
}

static const char* get_originator_object_from_add_return_data(const amxc_var_t* const return_data) {
    const amxc_var_t* object = amxc_var_get_path(return_data, "object", AMXC_VAR_FLAG_DEFAULT);
    assert(object != NULL && "Expected 'object' field to be available");
    assert(amxc_var_type_of(object) == AMXC_VAR_ID_CSTRING && "Expected 'object' to be cstring type");

    return amxc_var_constcast(cstring_t, object);
}

static const char* get_originator_instance_from_add_return_data(const amxc_var_t* const return_data) {
    const size_t index = get_index_from_add_return_data(return_data);
    const char* object = get_originator_object_from_add_return_data(return_data);

    const char format[] = "%s%lu.";
    const int new_strbuff_size = snprintf(NULL, 0, format, object, index) + 1;
    assert(new_strbuff_size >= 0);
    char* result = (char*) malloc(new_strbuff_size);
    assert(snprintf(result, new_strbuff_size, format, object, index));
    return result;
}

typedef struct _table_entry {
    uint32_t forwarding_instance_index;
    const char* base_object;
    amxc_htable_it_t it;
} table_entry_t;

static void delete_table_entry(UNUSED const char* key, amxc_htable_it_t* hit) {
    table_entry_t* entry = amxc_container_of(hit, table_entry_t, it);

    amxc_htable_it_take(hit);
    free((void*) entry->base_object);
    free(entry);
}

rmi_return_code_t route_event_manager_add_forwarding_instance(route_event_manager_t* self,
                                                              data_model_interface_t* data_model_interface,
                                                              const char* base_object,
                                                              const char* originator_netdev_object,
                                                              amxc_var_t* forwarding_instance_data) {
    uint32_t added_object_index = 0;
    int result = 0;
    table_entry_t* table_entry = NULL;

    if(amxc_htable_get(self->route_lut, originator_netdev_object)) {
        SAH_TRACEZ_INFO(ME, "Not adding new instance: duplicate key [%s]", originator_netdev_object);
        return rmi_e_duplicate;
    }

    if(data_model_interface_add_ip_forwarding_instance(data_model_interface,
                                                       base_object,
                                                       forwarding_instance_data,
                                                       &added_object_index) != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to add Forwarding instance to Router");
        return rmi_error;
    }

    SAH_TRACEZ_INFO(ME, "Mapping originator [%s] to Routing Router IP Forwarding index [%u]", originator_netdev_object, added_object_index);

    table_entry = (table_entry_t*) malloc(sizeof(table_entry_t));
    assert(table_entry != NULL);
    result = amxc_htable_it_init(&(table_entry->it));
    assert(result == 0);
    table_entry->forwarding_instance_index = added_object_index;
    table_entry->base_object = strdup(base_object);

    result = amxc_htable_insert(self->route_lut, originator_netdev_object, &table_entry->it);
    assert(result == 0);
    SAH_TRACEZ_INFO(ME, "Route event added to route_event_manager");
    return rmi_ok;
}

rmi_return_code_t route_event_manager_netdev_route_event_add(route_event_manager_t* self,
                                                             data_model_interface_t* data_model_interface,
                                                             const char* base_object,
                                                             const amxc_var_t* const event_data,
                                                             amxc_var_t* forwarding_instance_data) {
    const char* netdev_originator = NULL;
    rmi_return_code_t return_value = rmi_error;

    netdev_originator = get_originator_instance_from_add_return_data(event_data);

    return_value = route_event_manager_add_forwarding_instance(self,
                                                               data_model_interface,
                                                               base_object,
                                                               netdev_originator,
                                                               forwarding_instance_data);
    free((void*) netdev_originator);

    return return_value;
}

rmi_return_code_t route_event_manager_netdev_route_event_remove(route_event_manager_t* self,
                                                                data_model_interface_t* data_model_interface,
                                                                const amxc_var_t* const data) {
    const char* netdev_originator = NULL;
    amxc_htable_it_t* entry = NULL;
    table_entry_t* table_entry = NULL;
    rmi_return_code_t return_code = rmi_error;

    netdev_originator = get_originator_instance_from_add_return_data(data);
    entry = amxc_htable_get(self->route_lut, netdev_originator);
    free((void*) netdev_originator);

    if(entry == NULL) {
        SAH_TRACEZ_ERROR(ME, "Could not find IP Forwarding for NetDev originator [%s]", netdev_originator);
        return rmi_error;
    }

    assert(amxc_htable_it_get_next_key(entry) == NULL && "Index numbers should be unique");

    table_entry = amxc_container_of(entry, table_entry_t, it);
    return_code = data_model_interface_remove_ip_forwarding_instance(data_model_interface,
                                                                     table_entry->forwarding_instance_index,
                                                                     table_entry->base_object);
    if(return_code != rmi_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to remove IP Forwarding instance from Router");
        return rmi_error;
    }

    // Remove/de-allocate only when all actions have succeeded
    amxc_htable_it_clean(&(table_entry->it), delete_table_entry);

    return rmi_ok;
}

rmi_return_code_t route_event_manager_constructor(route_event_manager_t* self, amxb_bus_ctx_t* context) {
    amxc_htable_t* route_lut = NULL;

    SAH_TRACEZ_INFO(ME, "Constructing route_event_manager object");

    self->context = NULL;
    self->route_lut = NULL;

    if(amxc_htable_new(&route_lut, 32) != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to allocate & initialize route lut");
        return rmi_error;
    }
    assert(route_lut != NULL);

    self->context = context;
    self->route_lut = route_lut;
    SAH_TRACEZ_INFO(ME, "Constructed route_event_manager_t object");
    return rmi_ok;
}

rmi_return_code_t route_event_manager_destructor(route_event_manager_t* self) {
    self->context = NULL;
    amxc_htable_delete(&(self->route_lut), delete_table_entry);

    return rmi_ok;
}
