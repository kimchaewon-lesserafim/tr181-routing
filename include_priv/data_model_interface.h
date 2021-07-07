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

#ifndef __DATA_MODEL_INTERFACE_H__
#define __DATA_MODEL_INTERFACE_H__

#include <amxc/amxc.h>

#include <amxp/amxp.h>
#include <amxp/amxp_signal.h>

#include <amxd/amxd_types.h>

#include <amxb/amxb.h>
#include <amxo/amxo.h>

typedef struct _data_model_interface {
    amxb_bus_ctx_t* context;
} data_model_interface_t;

rmi_return_code_t data_model_interface_add_ip_forwarding_instance(data_model_interface_t* self,
                                                                  const char* base_object,
                                                                  amxc_var_t* forwarding_instance_data,
                                                                  uint32_t* created_route_index);
rmi_return_code_t data_model_interface_remove_ip_forwarding_instance(data_model_interface_t* self,
                                                                     uint32_t forwarding_index,
                                                                     const char* base_object);
rmi_return_code_t data_model_interface_add_router(data_model_interface_t* self,
                                                  const char* name,
                                                  amxc_var_t* values,
                                                  uint32_t* router_index);
rmi_return_code_t data_model_interface_remove_router(data_model_interface_t* self,
                                                     uint32_t index);
rmi_return_code_t data_model_interface_list(data_model_interface_t* self);
rmi_return_code_t data_model_interface_get_instance_data(data_model_interface_t* self,
                                                         const char* object,
                                                         amxc_var_t* data);
int data_model_interface_get_object_instance_indexes(data_model_interface_t* self,
                                                     const char* object,
                                                     uint32_t** indexes);


rmi_return_code_t data_model_interface_constructor(data_model_interface_t* self, amxo_parser_t* parser);
rmi_return_code_t data_model_interface_destructor(data_model_interface_t* self);


#endif // __DATA_MODEL_INTERFACE_H__
