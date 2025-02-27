/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2022 SoftAtHome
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
#include "routing_manager.h"
#include "netdev_interface_name.h"
#include "netmodel/common_api.h"
#include "routing_ipvforwarding_info.h"

#include <amxb/amxb.h>
#include <amxd/amxd_object.h>

#include <stdlib.h>
#include <string.h>

/**********************************************************
* Type definitions
**********************************************************/

/**********************************************************
* Macro definitions
**********************************************************/

#define NETDEV_LINK_INDEX_OFFSET (2)

/**********************************************************
* Variable declarations
**********************************************************/

static amxc_var_t interfaces;

/**********************************************************
* Function Prototypes
**********************************************************/

static cstring_t netdev_get_interface(int link);
/**********************************************************
* Functions
**********************************************************/

static cstring_t netdev_get_interface(int link) {
    SAH_TRACEZ_IN(ME);
    amxc_var_t query;
    amxc_string_t path;
    cstring_t interface = NULL;
    amxc_var_init(&query);
    amxc_string_init(&path, 0);

    amxc_string_setf(&path, "NetDev.Link.%d.", link);
    if(AMXB_STATUS_OK == amxb_get(routing_manager_get_netdev_context(), amxc_string_get(&path, 0), 0, &query, 10)) {
        const cstring_t name = GETP_CHAR(&query, "0.0.Name");
        if(name != NULL) {
            interface = strdup(name);
        }
    }

    amxc_string_clean(&path);
    amxc_var_clean(&query);
    SAH_TRACEZ_OUT(ME);
    return interface;
}

rmi_return_code_t netdev_set_interface_name(const cstring_t path, amxd_object_t* object) {
    SAH_TRACEZ_IN(ME);
    cstring_t interface = NULL;
    cstring_t interface_name = NULL;
    rmi_return_code_t rc = rmi_error;
    int index = -1;

    when_str_empty_trace(path, exit, ERROR, "Bad input path variable");
    when_null_trace(object, exit, ERROR, "Bad input object variable");

    index = netdev_link_from_path(path);
    when_false_trace(index != 0, exit, ERROR, "Failed to get the index for %s", path);
    interface = netdev_get_interface(index);
    when_null_trace(interface, exit, ERROR, "Failed to find the interface name for %s", path);
    amxd_object_set_value(cstring_t, object, "Interface", interface);
    rc = rmi_ok;
exit:
    free(interface);
    free(interface_name);
    SAH_TRACEZ_OUT(ME);
    return rc;
}

int netdev_link_from_path(const cstring_t path) {
    SAH_TRACEZ_IN(ME);
    int index = 0;
    amxc_string_t str;
    amxc_llist_t words;

    amxc_string_init(&str, 0);
    amxc_llist_init(&words);

    when_null(path, exit);
    amxc_string_set(&str, path);
    if(AMXC_STRING_SPLIT_OK == amxc_string_split_to_llist(&str, &words, '.')) {
        const cstring_t netdev_index_word = amxc_string_get_text_from_llist(&words, NETDEV_LINK_INDEX_OFFSET);
        if(NULL != netdev_index_word) {
            index = atoi(netdev_index_word);
        }
    }

exit:
    amxc_llist_clean(&words, amxc_string_list_it_free);
    amxc_string_clean(&str);
    SAH_TRACEZ_OUT(ME);
    return index;
}

void netdev_interface_name_init(void) {
    SAH_TRACEZ_IN(ME);
    amxc_var_init(&interfaces);
    amxc_var_set_type(&interfaces, AMXC_VAR_ID_HTABLE);
    SAH_TRACEZ_OUT(ME);
}

void netdev_interface_name_cleanup(void) {
    SAH_TRACEZ_IN(ME);
    amxc_var_clean(&interfaces);
    SAH_TRACEZ_OUT(ME);
}
