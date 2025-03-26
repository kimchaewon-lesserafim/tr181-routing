/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2025 SoftAtHome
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

#include "test_routing_policy.h"
#include "routing_policy.h"
#include "routing_manager.h"
#include "test_utils.h"
#include "../mocks/mock_netmodel.h"

#include <stdlib.h>
#include <setjmp.h>
#include <cmocka.h>
#include <string.h>
#include <stdio.h>
#include <amxc/amxc_macros.h>

static const cstring_t get_vendor_prefix(void) {
    return GET_CHAR(amxo_parser_get_config(routing_manager_get_parser(), "global_vendor_prefix_"), NULL);
}

void test_create_policy(UNUSED void** state) {
    amxd_trans_t trans;
    amxd_dm_t* dm = NULL;
    amxd_object_t* policy = NULL;
    amxc_var_t nm_cb_data;

    dm = test_get_dm();

    amxd_trans_init(&trans);
    amxd_trans_select_pathf(&trans, "Routing.%sPolicy",
                            get_vendor_prefix());
    amxd_trans_add_inst(&trans, 0, NULL);

    amxd_trans_set_value(cstring_t, &trans, "Alias", "my_policy");
    amxd_trans_set_value(cstring_t, &trans, "SourceInterface", "Device.IP.Interface.4");
    amxd_trans_set_value(cstring_t, &trans, "RouteTable", "Device.Routing.Router.1");
    amxd_trans_set_value(cstring_t, &trans, "SourceIPPrefix", "192.168.2.0/24");
    amxd_trans_set_value(cstring_t, &trans, "DestIPPrefix", "80.80.80.0/24");
    amxd_trans_set_value(uint32_t, &trans, "SourcePort", 555);
    amxd_trans_set_value(uint32_t, &trans, "SourcePortRangeMax", 566);
    amxd_trans_set_value(uint32_t, &trans, "DestPort", 444);
    amxd_trans_set_value(uint32_t, &trans, "DestPortRangeMax", 455);
    amxd_trans_set_value(uint32_t, &trans, "Protocol", 17);
    amxd_trans_set_value(bool, &trans, "Enable", 1);

    assert_int_equal(amxd_trans_apply(&trans, dm), amxd_status_ok);
    amxd_trans_clean(&trans);
    test_handle_events();

    policy = amxd_dm_findf(dm, "Routing.%sPolicy.[Alias == 'my_policy']", get_vendor_prefix());
    assert_non_null(policy);

    // policy is in Error state because SourceInterface is specified but not yet resolved
    check_str_param_equals(policy, "Status", "Error");

    amxc_var_init(&nm_cb_data);
    amxc_var_set(cstring_t, &nm_cb_data, "br-guest");
    trigger_getFirstParameter_callback(&nm_cb_data);
    amxc_var_clean(&nm_cb_data);

    check_str_param_equals(policy, "Status", "Enabled");

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, policy);
    amxd_trans_set_value(cstring_t, &trans, "DestInterface", "Device.IP.Interface.2");
    assert_int_equal(amxd_trans_apply(&trans, dm), amxd_status_ok);
    amxd_trans_clean(&trans);
    test_handle_events();

    check_str_param_equals(policy, "Status", "Error");

    amxc_var_init(&nm_cb_data);
    amxc_var_set(cstring_t, &nm_cb_data, "eth1");
    trigger_getFirstParameter_callback(&nm_cb_data);
    amxc_var_clean(&nm_cb_data);

    check_str_param_equals(policy, "Status", "Enabled");

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, policy);
    amxd_trans_set_value(bool, &trans, "Enable", 0);
    assert_int_equal(amxd_trans_apply(&trans, dm), amxd_status_ok);
    amxd_trans_clean(&trans);
    test_handle_events();

    check_str_param_equals(policy, "Status", "Disabled");
}