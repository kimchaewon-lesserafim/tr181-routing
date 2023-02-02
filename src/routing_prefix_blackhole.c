/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2023 SoftAtHome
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

#include "routing_prefix_blackhole.h"

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_event.h>
#include <amxd/amxd_transaction.h>


/**********************************************************
* Type definitions
**********************************************************/

#define DEFAULT_PREFIX_BLACKHOLE_ALIAS "prefix_blackhole-default"
#define string_empty(x) ((x == NULL) || (*x == '\0'))

/**********************************************************
* Variable declarations
**********************************************************/

/**********************************************************
* Function Prototypes
**********************************************************/

/**********************************************************
* Functions
**********************************************************/

void routing_prefix_blackhole_update(const char* prefix) {
    amxd_trans_t trans;
    amxd_object_t* prefix_blackhole_instance = NULL;
    amxd_status_t status = amxd_status_unknown_error;
    amxc_string_t prefix_blackhole_path;

    amxd_trans_init(&trans);
    amxc_string_init(&prefix_blackhole_path, 0);

    amxc_string_setf(&prefix_blackhole_path, "Routing.Router.1.IPv6Forwarding.%s.", DEFAULT_PREFIX_BLACKHOLE_ALIAS);

    prefix_blackhole_instance = amxd_dm_findf(routing_manager_get_dm(), "%s", amxc_string_get(&prefix_blackhole_path, 0));
    when_null_trace(prefix_blackhole_instance, exit, ERROR, "Could not find the default prefix blackhole instance '%s'", amxc_string_get(&prefix_blackhole_path, 0));
    amxd_trans_select_object(&trans, prefix_blackhole_instance);

    if(string_empty(prefix)) {
        amxd_trans_set_value(bool, &trans, "Enable", false);
        amxd_trans_set_value(cstring_t, &trans, "DestIPPrefix", "");
    } else {
        amxd_trans_set_value(bool, &trans, "Enable", true);
        amxd_trans_set_value(cstring_t, &trans, "DestIPPrefix", prefix);
        amxd_trans_set_value(cstring_t, &trans, "Type", "Blackhole");
        amxd_trans_set_value(cstring_t, &trans, "Interface", "Device.IP.Interface.1.");
        amxd_trans_set_value(cstring_t, &trans, "NextHop", "");
    }

    status = amxd_trans_apply(&trans, routing_manager_get_dm());
    when_failed_trace(status, exit, ERROR, "Failed to excute transaction for %s", amxc_string_get(&prefix_blackhole_path, 0));

exit:
    amxd_trans_clean(&trans);
    amxc_string_clean(&prefix_blackhole_path);
}

void _route_information_prefix_changed(UNUSED const char* const event_name,
                                       const amxc_var_t* const event_data,
                                       UNUSED void* const priv) {
    routing_prefix_blackhole_update(GETP_CHAR(event_data, "parameters.Prefix.to"));
}