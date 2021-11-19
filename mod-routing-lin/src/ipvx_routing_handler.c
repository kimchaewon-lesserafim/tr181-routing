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

#include <stdlib.h>
#include <string.h>
#include <debug/sahtrace.h>
#include <stdio.h>
#include <netinet/in.h>
#include <net/route.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <net/if.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>
#include <errno.h>

#include "ipvx_route_handler.h"

#define ME "routing_lin"

#define set_ipv4_address(route_item, address)  do {                        \
        struct sockaddr_in* addr = NULL;                                   \
        addr = (struct sockaddr_in*) &(route_item);                        \
        addr->sin_family = AF_INET;                                        \
        addr->sin_addr.s_addr = (address);                                 \
} while(0)


static int ipv4_route_action(const amxc_var_t* data, int fd, int action);
static bool ipvx_route_action(const amxc_var_t* const data, int action);

bool ipvx_route_add(const amxc_var_t* const data) {
    return ipvx_route_action(data, SIOCADDRT);
}

bool ipvx_route_remove(const amxc_var_t* const data) {
    return ipvx_route_action(data, SIOCDELRT);
}

static bool ipvx_route_action(const amxc_var_t* const data, int action) {
    bool rc = false;
    int ioctl_rc = -1;
    ipvx_t version = IPV4;
    int fd = -1;

    when_null(data, exit);
    version = (ipvx_t) GETP_UINT32(data, "IPVx");
    fd = socket((IPV4 == version) ? AF_INET : AF_INET6, SOCK_DGRAM, IPPROTO_IP);
    when_true((-1 == fd), exit);

    rc = true;
    if(IPV4 == version) {
        ioctl_rc = ipv4_route_action(data, fd, action);

    } else {
        struct in6_rtmsg route;
        memset(&route, 0, sizeof(route));
        inet_pton(AF_INET6, GETP_CHAR(data, "IPv6Prefix"), &route.rtmsg_dst);
        route.rtmsg_ifindex = (int) if_nametoindex(GETP_CHAR(data, "Interface"));
        route.rtmsg_flags = RTF_UP;
        ioctl_rc = ioctl(fd, action, &route);
    }


    if(-1 == ioctl_rc) {
        int err = errno;
        SAH_TRACEZ_ERROR(ME, "Cannot perform action %d on route %d", action, err);
        rc = false;
    }

exit:
    if(-1 != fd) {
        close(fd);
    }
    return rc;
}

static int ipv4_route_action(const amxc_var_t* data, int fd, int action) {
    int ioctl_rc;
    struct rtentry route;
    memset(&route, 0, sizeof(route));

    set_ipv4_address(route.rt_gateway, inet_addr(GETP_CHAR(data, "GatewayIPAddress")));
    set_ipv4_address(route.rt_dst, inet_addr(GETP_CHAR(data, "DestIPAddress")));
    set_ipv4_address(route.rt_genmask, inet_addr(GETP_CHAR(data, "DestSubnetMask")));

    route.rt_dev = (char*) GETP_CHAR(data, "Interface");
    route.rt_flags = RTF_UP | RTF_GATEWAY;
    route.rt_metric = 0;
    ioctl_rc = ioctl(fd, action, &route);
    return ioctl_rc;
}


