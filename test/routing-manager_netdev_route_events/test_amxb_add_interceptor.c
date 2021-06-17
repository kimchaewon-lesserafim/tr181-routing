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
#include "test_amxb_add_interceptor.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>


static amxc_llist_t intercepted_calls;

int __real_amxb_add(amxb_bus_ctx_t* const bus_ctx,
                    const char* object,
                    uint32_t index,
                    const char* name,
                    amxc_var_t* values,
                    amxc_var_t* ret,
                    int timeout);

/*typedef struct _amxb_add_call_params {
    amxb_bust_ctx_t* bus_ctx;
    const char* object;
    uint32_t index;
    const char* name;
    amxc_var_t* values;
    amxc_var_t* ret;
    int timeout;
    int return_value;
   } amxb_add_call_params_t;*/

void llist_it_amxb_add_call_params_delete(amxc_llist_it_t* it) {
    amxb_add_call_params_t* call_params = amxc_container_of(it, amxb_add_call_params_t, it);

    free((void*) call_params->object);
    free((void*) call_params->name);
    amxc_var_delete(&call_params->values);
    amxc_var_delete(&call_params->ret);

    free(call_params);
}

static int safe_amxc_var_copy_new(amxc_var_t** dst, amxc_var_t* src) {
    if(src == NULL) {
        *dst = NULL;
        return 0;
    }

    int result = amxc_var_new(dst);
    when_failed(result, error_exit);

    result = amxc_var_copy(*dst,
                           src);
    when_failed(result, clean_up_on_error_1);

    return 0;

clean_up_on_error_1:
    amxc_var_delete(dst);
error_exit:
    return -1;
}

int __wrap_amxb_add(amxb_bus_ctx_t* const bus_ctx,
                    const char* object,
                    uint32_t index,
                    const char* name,
                    amxc_var_t* values,
                    amxc_var_t* ret,
                    int timeout) {
    amxb_add_call_params_t* intercepted_params = malloc(sizeof(amxb_add_call_params_t));
    when_null(intercepted_params, error_exit);
    amxc_llist_it_init(&intercepted_params->it);

    intercepted_params->bus_ctx = bus_ctx;

    intercepted_params->object = strdup(object);
    when_null(intercepted_params->object, clean_up_on_error_1);

    intercepted_params->index = index;

    if(name == NULL) {
        intercepted_params->name = NULL;
    } else {
        intercepted_params->name = strdup(name);
        when_null(intercepted_params->name, clean_up_on_error_2);
    }

    int result = safe_amxc_var_copy_new(&intercepted_params->values,
                                        values);
    when_failed(result, clean_up_on_error_3);

    intercepted_params->timeout = timeout;

    int return_value = __real_amxb_add(bus_ctx,
                                       object,
                                       index,
                                       name,
                                       values,
                                       ret,
                                       timeout);

    result = safe_amxc_var_copy_new(&intercepted_params->ret,
                                    ret);
    when_failed(result, clean_up_on_error_4);

    intercepted_params->return_value = return_value;

    result = amxc_llist_append(&intercepted_calls,
                               &intercepted_params->it);
    when_failed(result, clean_up_on_error_5);
    return 0;

clean_up_on_error_5:
    amxc_var_delete(&intercepted_params->ret);
clean_up_on_error_4:
    amxc_var_delete(&intercepted_params->values);
    // Undo add? (if not failed)
clean_up_on_error_3:
    free(intercepted_params->name);
clean_up_on_error_2:
    free(intercepted_params->object);
clean_up_on_error_1:
    free(intercepted_params);
error_exit:
    printf("Amxb_add interceptor failure\n");
    return -1;
}

int amxb_add_interceptor_init() {
    amxc_llist_init(&intercepted_calls);

    return 0;
}
int amxb_add_interceptor_clear() {
    amxc_llist_clean(&intercepted_calls, llist_it_amxb_add_call_params_delete);
    return 0;
}

int amxb_add_interceptor_get_intercepted_calls(amxc_llist_t** calls) {
    int result = amxc_llist_new(calls);
    when_failed(result, error_exit);

    result = amxc_llist_move(*calls, &intercepted_calls);
    when_failed(result, clean_up_on_error_1);

    return 0;

clean_up_on_error_1:
    amxc_llist_delete(calls, llist_it_amxb_add_call_params_delete);
error_exit:
    return -1;
}
