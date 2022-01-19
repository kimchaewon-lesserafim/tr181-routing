/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2021 SoftAtHome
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

#include "routing_route_information.h"
#include "netmodel/client.h"
#include "routing_manager.h"

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_object_event.h>
#include <amxd/amxd_transaction.h>

#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/icmp6.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <errno.h>
#include <arpa/inet.h>
#include <stdio.h>

/**********************************************************
* Type definitions
**********************************************************/

#define HEADER_OPTION_ROUTE_INFORMATION 24
#define OPTION_24_ROUTE_PREFIX_LENGTH_START_LOCATION 2
#define OPTION_24_ROUTE_PREFIX_LENGTH_LENGTH 1
#define OPTION_24_ROUTE_LIFETIME_START_LOCATION 4
#define OPTION_24_ROUTE_LIFETIME_LENGTH 4
#define OPTION_24_IPV6_ADDRESS_START_LOCATION OPTION_24_ROUTE_LIFETIME_START_LOCATION + OPTION_24_ROUTE_LIFETIME_LENGTH
#define OPTION_24_IPV6_ADDRESS_LENGTH 16
#define OPTION_24_TOTAL_LENGTH OPTION_24_IPV6_ADDRESS_START_LOCATION + OPTION_24_IPV6_ADDRESS_LENGTH

#define TIME_NOT_KNOWN "0001-01-01T00:00:00Z"
#define TIME_INFINITE "9999-12-31T23:59:59Z"

#define SUB_MAX_LENGTH 4 //'/256'

/**********************************************************
* Variable declarations
**********************************************************/

/**********************************************************
* Function Prototypes
**********************************************************/

static void socket_write_cb(int fd, void* priv);
static amxd_status_t handle_ra_sockaddr(struct sockaddr_in6* addr, amxc_var_t* ret);
static amxd_status_t get_route_information_options(struct nd_opt_hdr* option, ssize_t len, amxc_var_t* ret);
static void handle_option_24(const unsigned cstring_t binval, int length, amxc_var_t* ret_var);
static amxd_status_t set_ra_information(amxd_object_t* obj, amxc_var_t* ret);
static amxd_status_t set_ra_information_local(amxd_object_t* obj, const cstring_t prefix, const cstring_t source_router, amxc_ts_t* ts, const uint32_t lifetime_seconds);
static amxd_status_t set_timeout(intf_info_t* intf, uint32_t sec);
static void timeout_cb(amxp_timer_t* timer, void* priv);

/**********************************************************
* Functions
**********************************************************/

static void socket_write_cb(int fd, void* priv) {
    SAH_TRACE_IN();
    static union {
        uint8_t raw[1500];
        uint32_t align;
        struct nd_router_advert hdr;
    } buf;
    amxc_var_t var;
    amxd_status_t status = amxd_status_unknown_error;
    intf_info_t* intf = NULL;
    ssize_t len;
    socklen_t addrlen;
    struct sockaddr_in6 addr;

    amxc_var_init(&var);
    amxc_var_set_type(&var, AMXC_VAR_ID_HTABLE);

    intf = (intf_info_t*) priv;
    when_null(intf, exit);

    addrlen = sizeof(addr);
    len = recvfrom(fd, &buf, sizeof(buf), MSG_DONTWAIT, (struct sockaddr*) &addr, &addrlen);
    if((len < (ssize_t) sizeof(struct nd_router_advert)) || (buf.hdr.nd_ra_type != ND_ROUTER_ADVERT)) {
        SAH_TRACEZ_ERROR(ME, "Received wrong type: %d -> ignore", buf.hdr.nd_ra_type);
        goto exit;
    }

    status = handle_ra_sockaddr(&addr, &var);
    when_failed(status, exit);

    status = get_route_information_options((struct nd_opt_hdr*) ((&buf.hdr) + 1), len, &var);
    when_failed(status, exit);

    status = set_ra_information(intf->obj, &var);
    when_failed(status, exit);

    SAH_TRACEZ_INFO(ME, "Successfully handled ra message with type: %u, code:%u", buf.hdr.nd_ra_type, buf.hdr.nd_ra_code);
exit:
    amxc_var_clean(&var);
    if(status != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to handle ra message");
    }
    SAH_TRACE_OUT();
    return;
}

static amxd_status_t handle_ra_sockaddr(struct sockaddr_in6* addr, amxc_var_t* ret) {
    amxd_status_t status = amxd_status_unknown_error;
    char addrstr[INET6_ADDRSTRLEN];

    when_null_trace(inet_ntop(AF_INET6, &addr->sin6_addr, addrstr, INET6_ADDRSTRLEN), exit, ERROR, "Failed to get the source router");
    amxc_var_add_key(cstring_t, ret, "SourceRouter", addrstr);

    status = amxd_status_ok;
exit:
    return status;
}

static amxd_status_t get_route_information_options(struct nd_opt_hdr* option, ssize_t len, amxc_var_t* ret) {
    amxd_status_t status = amxd_status_invalid_value;
    uint32_t option_length = 0;

    for(uint32_t i = 0; i < (len - sizeof(struct nd_router_advert)); i += option_length) {
        option = (struct nd_opt_hdr*) ((uint8_t*) option + option_length);
        option_length = option->nd_opt_len * 8;

        if((option_length == 0) || (option_length > len - i - sizeof(struct nd_router_advert))) {
            SAH_TRACEZ_ERROR(ME, "Incorrect length for option with type: %d, option length: %d, currently at byte %d", option->nd_opt_type, option_length, i);
            goto exit;
        }

        if(option->nd_opt_type == HEADER_OPTION_ROUTE_INFORMATION) {
            handle_option_24((const unsigned cstring_t) option, option_length, ret);
        }
    }

    status = amxd_status_ok;
exit:
    return status;
}

static void handle_option_24(const unsigned cstring_t binval, int length, amxc_var_t* ret_var) {
    char buf[INET6_ADDRSTRLEN + SUB_MAX_LENGTH];
    char sub_str[SUB_MAX_LENGTH + 1];
    uint8_t subnet = 0;
    struct in6_addr addr;
    uint32_t seconds_to_add = 0;
    amxc_ts_t ts;

    when_null(ret_var, exit);
    when_str_empty(binval, exit);
    when_false_trace(length == OPTION_24_TOTAL_LENGTH, exit, ERROR, "bad option24 length");

    //handle RouteLifetime
    memcpy(&seconds_to_add, &binval[OPTION_24_ROUTE_LIFETIME_START_LOCATION], OPTION_24_ROUTE_LIFETIME_LENGTH);
    seconds_to_add = ntohl(seconds_to_add);
    when_false(amxc_ts_now(&ts) != -1, exit);

    if(seconds_to_add == 0) {
        amxc_ts_parse(&ts, TIME_NOT_KNOWN, strlen(TIME_NOT_KNOWN));
    } else if(seconds_to_add == UINT32_MAX) {
        amxc_ts_parse(&ts, TIME_INFINITE, strlen(TIME_INFINITE));
    } else {
        ts.sec += seconds_to_add;
        amxc_var_add_key(uint32_t, ret_var, "lifetime_seconds", seconds_to_add);
    }
    amxc_var_add_key(amxc_ts_t, ret_var, "RouteLifetime", &ts);

    //handle Prefix
    memcpy(&addr, &binval[OPTION_24_IPV6_ADDRESS_START_LOCATION], OPTION_24_IPV6_ADDRESS_LENGTH);
    when_null_trace(inet_ntop(AF_INET6, &addr, buf, INET6_ADDRSTRLEN), exit, ERROR, "Failed to convert binary data to ipv6 addr");

    //handle Subnet
    memcpy(&subnet, &binval[OPTION_24_ROUTE_PREFIX_LENGTH_START_LOCATION], OPTION_24_ROUTE_PREFIX_LENGTH_LENGTH);
    sprintf(sub_str, "/%d", subnet);
    strncat(buf, sub_str, SUB_MAX_LENGTH + 1);
    amxc_var_add_key(cstring_t, ret_var, "Prefix", buf);

exit:
    return;
}

static amxd_status_t set_ra_information(amxd_object_t* obj, amxc_var_t* ret) {
    amxd_status_t status = amxd_status_unknown_error;
    const cstring_t prefix = GET_CHAR(ret, "Prefix");
    const cstring_t source_router = GET_CHAR(ret, "SourceRouter");
    const uint32_t lifetime_seconds = GET_UINT32(ret, "lifetime_seconds");
    amxc_ts_t* ts = amxc_var_dyncast(amxc_ts_t, amxc_var_get_key(ret, "RouteLifetime", AMXC_VAR_FLAG_DEFAULT));

    prefix = (prefix == NULL ? "" : prefix);
    source_router = (source_router == NULL ? "" : source_router);
    if(ts == NULL) {
        ts = malloc(sizeof(amxc_ts_t));
        amxc_ts_parse(ts, TIME_NOT_KNOWN, strlen(TIME_NOT_KNOWN));
    }

    status = set_ra_information_local(obj, prefix, source_router, ts, lifetime_seconds);
    free(ts);
    return status;
}

static amxd_status_t set_ra_information_local(amxd_object_t* obj, const cstring_t prefix, const cstring_t source_router, amxc_ts_t* ts, const uint32_t lifetime_seconds) {
    amxd_status_t status = amxd_status_invalid_value;
    amxd_trans_t trans;

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, obj);

    amxd_trans_set_value(amxc_ts_t, &trans, "RouteLifetime", ts);
    amxd_trans_set_value(cstring_t, &trans, "SourceRouter", source_router);
    amxd_trans_set_value(cstring_t, &trans, "Prefix", prefix);
    status = amxd_trans_apply(&trans, routing_manager_get_dm());

    when_failed_trace(status, exit, ERROR, "Failed to apply transaction");

    if(lifetime_seconds != 0) {
        set_status_route_information(obj, ROUTE_INFORMATION_STATUS_FORWARD);
        status = set_timeout((intf_info_t*) obj->priv, lifetime_seconds);
    }
exit:
    amxd_trans_clean(&trans);
    return status;
}

void set_status_route_information(amxd_object_t* obj, int status) {
    amxd_trans_t trans;

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, obj);
    if(status == ROUTE_INFORMATION_STATUS_ERROR) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "Error");
    } else if(status == ROUTE_INFORMATION_STATUS_NO_FORWARD) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "NoForwardingEntry");
    } else if(status == ROUTE_INFORMATION_STATUS_LIFETIME_TIMEOUT) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "LifetimeTimeout");
    } else if(status == ROUTE_INFORMATION_STATUS_FORWARD) {
        amxd_trans_set_value(cstring_t, &trans, "Status", "ForwardingEntryCreated");
    } else {
        amxd_trans_set_value(cstring_t, &trans, "Status", "Error");
        SAH_TRACEZ_ERROR(ME, "Invalid status '%d' value is given", status);
        goto exit;
    }

    if(amxd_trans_apply(&trans, routing_manager_get_dm()) != amxd_status_ok) {
        SAH_TRACEZ_ERROR(ME, "Failed to set the status of an intf");
    }
exit:
    amxd_trans_clean(&trans);
}

static amxd_status_t set_timeout(intf_info_t* intf, uint32_t sec) {
    amxd_status_t status = amxd_status_unknown_error;
    int ret = -1;
    uint32_t msec = sec * 1000;

    when_null_trace(intf, exit, ERROR, "Invalid intf_info_t parameter was given");

    if(msec < sec) {
        msec = UINT32_MAX;
    }

    if(intf->timer == NULL) {
        ret = amxp_timer_new(&intf->timer, timeout_cb, (void*) intf);
        when_false_trace(ret == 0, exit, ERROR, "Failed to create a timer");
    }

    ret = amxp_timer_start(intf->timer, msec);
    when_false_trace(ret == 0, exit, ERROR, "Failed to start the timer");
    status = amxd_status_ok;
exit:
    return status;
}

static void timeout_cb(UNUSED amxp_timer_t* timer, void* priv) {
    amxd_status_t status = amxd_status_unknown_error;

    intf_info_t* intf = (intf_info_t*) priv;
    when_null(intf, exit);

    status = set_ra_information(intf->obj, NULL);
    when_failed_trace(status, exit, ERROR, "Failed to remove ra information from dm");

    set_status_route_information(intf->obj, ROUTE_INFORMATION_STATUS_LIFETIME_TIMEOUT);
exit:
    return;
}

amxd_status_t open_socket(intf_info_t* intf) {
    int ret = -1;
    struct icmp6_filter filter;
    struct ifreq ifr;
    amxd_status_t status = amxd_status_unknown_error;

    when_null_trace(intf, exit, ERROR, "Invalid intf_info_t parameter was given");
    when_str_empty_trace(intf->intf_name, exit, ERROR, "Invalid intf name parameter was given");
    when_false_trace(intf->socket_fd == -1, exit, WARNING, "Trying to open a socket that already is open");

    // Create socket
    intf->socket_fd = socket(AF_INET6, SOCK_RAW | SOCK_NONBLOCK, IPPROTO_ICMPV6);
    when_false_trace((intf->socket_fd >= 0), exit, ERROR, "Failed to execute 'socket'");

    // Set socket options
    ICMP6_FILTER_SETBLOCKALL(&filter);
    ICMP6_FILTER_SETPASS(ND_ROUTER_ADVERT, &filter);
    ret = setsockopt(intf->socket_fd, IPPROTO_ICMPV6, ICMP6_FILTER, &filter, sizeof(filter));
    when_false_trace((ret >= 0), exit, ERROR, "Failed to execute 'setsockopt'");

    // Bind to specific interface
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, intf->intf_name, sizeof(ifr.ifr_name) - 1);
    ret = setsockopt(intf->socket_fd, SOL_SOCKET, SO_BINDTODEVICE, (void*) &ifr, sizeof(ifr));
    when_false_trace((ret >= 0), exit, ERROR, "Failed to execute 'setsockopt' -> %s", strerror(errno));

    ret = amxo_connection_add(routing_manager_get_parser(), intf->socket_fd, socket_write_cb, NULL, AMXO_CUSTOM, (void*) intf);
    when_false_trace((ret == 0), exit, ERROR, "Failed to execute 'amxo_connection_add'");

    SAH_TRACEZ_INFO(ME, "Successfully opened a socket for intferface: %s", intf->intf_name);
    set_status_route_information(intf->obj, ROUTE_INFORMATION_STATUS_FORWARD);
    status = amxd_status_ok;
exit:
    if(status != amxd_status_ok) {
        set_status_route_information(intf->obj, ROUTE_INFORMATION_STATUS_ERROR);
        if(intf->socket_fd > 0) {
            close(intf->socket_fd);
        }
    }
    return status;
}

amxd_status_t close_socket(intf_info_t* intf) {
    int ret = -1;
    amxd_status_t status = amxd_status_unknown_error;

    when_null_trace(intf, exit, ERROR, "Invalid intf_info_t parameter was given");
    if(intf->socket_fd == -1) {
        SAH_TRACEZ_WARNING(ME, "Trying to close a socket that was not opened yet");
        status = amxd_status_ok;
        goto exit;
    }
    if(intf->timer != NULL) {
        ret = amxp_timer_stop(intf->timer);
        when_false_trace((ret == 0), exit, ERROR, "Failed to stop the timer");
        amxp_timer_delete(&intf->timer);
    }

    status = set_ra_information(intf->obj, NULL);
    when_failed_trace(status, exit, ERROR, "Failed to remove ra information from dm");

    ret = amxo_connection_remove(routing_manager_get_parser(), intf->socket_fd);
    when_false_status((ret == 0), exit, status = amxd_status_invalid_arg);

    ret = close(intf->socket_fd);
    when_false_status((ret != -1), exit, status = amxd_status_invalid_arg);
    intf->socket_fd = -1;

    set_status_route_information(intf->obj, ROUTE_INFORMATION_STATUS_NO_FORWARD);
    SAH_TRACEZ_INFO(ME, "Successfully closed the socket, for intferface with path: %s", intf->intf_path);
exit:
    if(status != amxd_status_ok) {
        set_status_route_information(intf->obj, ROUTE_INFORMATION_STATUS_ERROR);
    }
    return status;
}
