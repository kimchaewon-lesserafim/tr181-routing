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
#include <debug/sahtrace_macros.h>
#include <stdio.h>
#include <netinet/in.h>
#include <net/route.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/rtnetlink.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>
#include <errno.h>

#include "ipvx_route_handler.h"

#include "mod_routing_lin.h"
#define ME "mod-routing"

#define IPV6_ROUTE_TYPE_NORMAL "Normal"
#define IPV6_ROUTE_TYPE_RECEIVE "Receive"
#define IPV6_ROUTE_TYPE_BLACKHOLE "Blackhole"
#define IPV6_ROUTE_TYPE_UNREACHABLE "Unreachable"
#define IPV6_ROUTE_TYPE_PROHIBIT "Prohibit"
#define IPV6_ROUTE_TYPE_ANYCAST "Anycast"
#define IPV6_ROUTE_TYPE_MULTICAST "Multicast"

#define str_empty(s) ((s) == NULL || (s)[0] == '\0')

struct _rtnlmsg {
    unsigned int buflen;
    unsigned short hdrlen;
    struct nlmsghdr* nlmsg;
    char buf[0];
};

typedef struct _rtnlmsg rtnlmsg_t;

static union {
    char raw[8192];
    rtnlmsg_t msg;
} static_rtnlmsg_buffer = {.msg = {.buflen = 8192, .hdrlen = 0, .nlmsg = (struct nlmsghdr*) static_rtnlmsg_buffer.msg.buf}};

static rtnlmsg_t* rtnlmsg_instance(void) {
    SAH_TRACEZ_IN(ME);
    SAH_TRACEZ_OUT(ME);
    return &static_rtnlmsg_buffer.msg;
}

static int rta_addSubAttr(struct rtattr* rta, unsigned int maxlen, unsigned short type, unsigned short sub_len, const void* sub_data) {
    unsigned short len = RTA_LENGTH(sub_len);
    struct rtattr* subrta;

    if((unsigned int) RTA_ALIGN(rta->rta_len) + len > maxlen) {
        SAH_TRACEZ_ERROR(ME, "Not enough room to add attribute %hu to struct rtattr (%lu bytes short)",
                         type, (unsigned long) (maxlen - RTA_ALIGN(rta->rta_len) + len));
        return -1;
    }
    subrta = (struct rtattr*) (((char*) rta) + RTA_ALIGN(rta->rta_len));
    subrta->rta_type = type;
    subrta->rta_len = len;
    memcpy(RTA_DATA(subrta), sub_data, sub_len);
    rta->rta_len = NLMSG_ALIGN(rta->rta_len) + len;
    return 0;
}

static void rtnlmsg_addAttr(rtnlmsg_t* msg, unsigned short type, unsigned short len, const void* data) {
    SAH_TRACEZ_IN(ME);
    unsigned short rtalen = RTA_LENGTH(len);
    if((unsigned int) NLMSG_ALIGN(msg->nlmsg->nlmsg_len) + rtalen + ((char*) msg->nlmsg - (char*) msg) > msg->buflen) {
        SAH_TRACEZ_ERROR(ME, "Not enough room to add attribute %hu to netlink message (%lu bytes short)", type,
                         (unsigned long) (NLMSG_ALIGN(msg->nlmsg->nlmsg_len) + rtalen + ((char*) msg->nlmsg - (char*) msg) - msg->buflen));
        goto exit;
    }
    struct rtattr* rta = (struct rtattr*) (((char*) msg->nlmsg) + NLMSG_ALIGN(msg->nlmsg->nlmsg_len));
    rta->rta_type = type;
    rta->rta_len = rtalen;
    if(len > 0) {
        memcpy(RTA_DATA(rta), data, len);
    }
    msg->nlmsg->nlmsg_len = NLMSG_ALIGN(msg->nlmsg->nlmsg_len) + rtalen;
exit:
    SAH_TRACEZ_OUT(ME);
}

static void rtnlmsg_initialize(rtnlmsg_t* msg, unsigned int buflen, unsigned short type, unsigned short hdrlen, unsigned short flags) {
    SAH_TRACEZ_IN(ME);
    memset(msg, 0, buflen);
    msg->buflen = buflen;
    msg->hdrlen = hdrlen;
    msg->nlmsg = (struct nlmsghdr*) msg->buf;
    msg->nlmsg->nlmsg_len = NLMSG_LENGTH(hdrlen);
    msg->nlmsg->nlmsg_type = type;
    msg->nlmsg->nlmsg_flags = flags;
    SAH_TRACEZ_OUT(ME);
}

static int rtnl_send(int fd, rtnlmsg_t* msg) {
    SAH_TRACEZ_IN(ME);
    int rv = -1;
    struct iovec iov;
    struct msghdr msghdr;
    struct sockaddr_nl addr;

    when_null_trace(msg, exit, ERROR, "No rtnetlink message provided");
    when_null_trace(msg->nlmsg, exit, ERROR, "Does not contain netlink message");

    memset(&msghdr, 0, sizeof(struct msghdr));
    memset(&addr, 0, sizeof(struct sockaddr_nl));

    msg->nlmsg->nlmsg_seq = 1;
    msg->nlmsg->nlmsg_pid = 0;
    addr.nl_family = AF_NETLINK;

    iov.iov_base = msg->nlmsg;
    iov.iov_len = msg->nlmsg->nlmsg_len;

    msghdr.msg_name = &addr;
    msghdr.msg_namelen = sizeof(struct sockaddr_nl);
    msghdr.msg_iov = &iov;
    msghdr.msg_iovlen = 1;
    when_false_trace(sendmsg(fd, &msghdr, 0) > 0, exit, ERROR, "Failed to send netlink message, '%s'", strerror(errno));
    rv = 0;

exit:
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static int rtnl_response(int fd, rtnlmsg_t* msg) {
    struct iovec iov;
    struct msghdr msghdr;
    struct sockaddr_nl addr;
    int size;
    struct nlmsghdr* h;

    iov.iov_base = msg->nlmsg;
    iov.iov_len = msg->buflen - offsetof(rtnlmsg_t, buf);

    msghdr.msg_name = &addr;
    msghdr.msg_namelen = sizeof(addr);
    msghdr.msg_iov = &iov;
    msghdr.msg_iovlen = 1;

    while(1) {
        size = recvmsg(fd, &msghdr, 0);
        if(size == 0) {
            SAH_TRACEZ_ERROR(ME, "EOF on netlink");
            return -1;
        } else if(size < 0) {
            if((errno == EINTR) || (errno == EAGAIN)) {
                continue;
            }
            SAH_TRACEZ_ERROR(ME, "Failed to receive netlink message, '%s'", strerror(errno));
            return -1;
        }

        if(msghdr.msg_namelen != sizeof(addr)) {
            SAH_TRACEZ_ERROR(ME, "Invalid sender address length, %d != %d", (int) msghdr.msg_namelen, (int) sizeof(addr));
            return -1;
        }

        h = (struct nlmsghdr*) msg->nlmsg;
        while(size >= (int) sizeof(*h)) {
            int len = h->nlmsg_len;
            int l = len - sizeof(*h);

            if((l < 0) || (len > size)) {
                SAH_TRACEZ_ERROR(ME, "Malformed message (%d, %d, %d)", l, len, size);
                return -1;
            }

            if(h->nlmsg_type == NLMSG_ERROR) {
                struct nlmsgerr* err = (struct nlmsgerr*) NLMSG_DATA(h);
                int error = err->error;

                if(l < (int) sizeof(struct nlmsgerr)) {
                    SAH_TRACEZ_ERROR(ME, "ERROR truncated");
                    return -1;
                }

                if(!error) {
                    return 0;
                } else {
                    SAH_TRACEZ_ERROR(ME, "Netlink command failed, '%s'", strerror(-error));
                    return -1;
                }
            }

            SAH_TRACEZ_ERROR(ME, "Unexpected netlink reply");
            size -= NLMSG_ALIGN(len);
            h = (struct nlmsghdr*) ((char*) h + NLMSG_ALIGN(len));
        }
    }

    SAH_TRACEZ_ERROR(ME, "Failed to get the netlink command result");
    return -1;
}

static unsigned int ipv4_mask2plen(const char* param) {
    unsigned char mask[4];
    unsigned int plen = 0;
    int i = 0;

    when_str_empty(param, exit);
    when_false(inet_pton(AF_INET, param, mask) > 0, exit);

    while(i < 4) {
        unsigned char c = mask[i++];
        if(c == 0xff) {
            plen += 8;
        } else {
            while(c & 0x80) {
                plen++;
                c <<= 1;
            }
            break;
        }
    }

exit:
    return plen;
}

static bool ip_read(const int af, const char* param, unsigned char* addr) {
    bool result = false;

    when_str_empty(param, exit);
    when_null(addr, exit);

    result = inet_pton(af, param, addr) > 0;

exit:
    return result;
}

static bool ipv6_read_prefix(const char* param, unsigned char* addr, unsigned int* plen) {
    bool result = false;
    amxc_string_t ipv6_with_length;
    int pos_backslash;

    amxc_string_init(&ipv6_with_length, 0);

    when_null(addr, exit);
    when_null(plen, exit);
    *plen = 0;
    when_str_empty_status(param, exit, result = true);

    amxc_string_set(&ipv6_with_length, param);
    pos_backslash = amxc_string_search(&ipv6_with_length, "/", 0);
    if(pos_backslash >= 0) {
        when_false(sscanf(amxc_string_get(&ipv6_with_length, pos_backslash + 1), "%u", plen) == 1, exit);
        amxc_string_remove_at(&ipv6_with_length, pos_backslash, SIZE_MAX);
    } else {
        *plen = 128;
    }

    result = inet_pton(AF_INET6, amxc_string_get(&ipv6_with_length, 0), addr) > 0;

exit:
    amxc_string_clean(&ipv6_with_length);
    return result;
}

static int nl_routing_action(const amxc_var_t* data, unsigned short action_type) {
    SAH_TRACEZ_IN(ME);
    int rv = -1;
    rtnlmsg_t* msg = rtnlmsg_instance();
    const cstring_t interface_name = GET_CHAR(data, "interface_name");
    int fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
    unsigned int index = 0;
    unsigned short flags = NLM_F_REQUEST | NLM_F_ACK;
    ipvx_t version = (ipvx_t) GET_UINT32(data, "IPVx");
    const int af = (IPV4 == version) ? AF_INET : AF_INET6;
    const int addr_len = (IPV4 == version) ? 4 : 16;
    unsigned char addr[16];
    unsigned int plen;
    const cstring_t nexthop = GET_CHAR(data, (IPV4 == version ? "GatewayIPAddress" : "NextHop"));
    const int32_t metric = GET_INT32(data, "ForwardingMetric");
    const uint32_t mtu = GET_UINT32(get_prefixed_parameter_value(data, "MTU"), NULL);
    amxc_string_t trace;

    amxc_string_init(&trace, 0);
    amxc_string_appendf(&trace, "%s IPv%d route ", (action_type == RTM_NEWROUTE ? "Add" : "Delete"), (IPV4 == version ? 4 : 6));

    if(action_type == RTM_NEWROUTE) {
        flags |= NLM_F_CREATE;
    }
    rtnlmsg_initialize(msg, msg->buflen, action_type, sizeof(struct rtmsg), flags);

    struct rtmsg* rt = (struct rtmsg*) NLMSG_DATA(msg->nlmsg);
    rt->rtm_family = af;
    rt->rtm_table = RT_TABLE_MAIN;
    rt->rtm_protocol = RTPROT_BOOT;
    rt->rtm_scope = RT_SCOPE_UNIVERSE;
    rt->rtm_type = RTN_UNICAST;

    if(!str_empty(interface_name)) {
        index = if_nametoindex(interface_name);
        when_true_trace(index == 0, exit, ERROR, "Interface %s does not exist", interface_name);
        rtnlmsg_addAttr(msg, RTA_OIF, sizeof(unsigned int), &index);
        amxc_string_appendf(&trace, "device %s ", interface_name);
    }

    if(IPV4 == version) {
        const cstring_t mask = GET_CHAR(data, "DestSubnetMask");
        const cstring_t dest = GET_CHAR(data, "DestIPAddress");
        rt->rtm_dst_len = ipv4_mask2plen(mask);
        if(rt->rtm_dst_len != 0) {
            when_false_trace(ip_read(af, dest, addr), exit, ERROR, "Invalid DestIPAddress value");
            rtnlmsg_addAttr(msg, RTA_DST, addr_len, addr);
        }
        amxc_string_appendf(&trace, "%s/%s ", (dest ? dest : ""), (mask ? mask : ""));
    } else {
        const cstring_t type = GET_CHAR(data, "Type");
        const cstring_t dstip = GET_CHAR(data, "DestIPPrefix");
        const cstring_t srcip = GET_CHAR(get_prefixed_parameter_value(data, "SourceIPPrefix"), NULL);

        if(!str_empty(type)) {
            if(strcmp(type, IPV6_ROUTE_TYPE_UNREACHABLE) == 0) {
                rt->rtm_type = RTN_UNREACHABLE;
            } else if(strcmp(type, IPV6_ROUTE_TYPE_BLACKHOLE) == 0) {
                rt->rtm_type = RTN_BLACKHOLE;
            } else if(strcmp(type, IPV6_ROUTE_TYPE_PROHIBIT) == 0) {
                rt->rtm_type = RTN_PROHIBIT;
            } else if(strcmp(type, IPV6_ROUTE_TYPE_RECEIVE) == 0) {
                rt->rtm_type = RTN_LOCAL;
            } else if(strcmp(type, IPV6_ROUTE_TYPE_NORMAL) == 0) {
                rt->rtm_type = RTN_UNICAST;
            } else if(strcmp(type, IPV6_ROUTE_TYPE_ANYCAST) == 0) {
                rt->rtm_type = RTN_ANYCAST;
            } else if(strcmp(type, IPV6_ROUTE_TYPE_MULTICAST) == 0) {
                rt->rtm_type = RTN_MULTICAST;
            } else {
                SAH_TRACEZ_ERROR(ME, "Failed to find a valid type %s", type);
            }
        }
        amxc_string_appendf(&trace, "type %d ", (int) rt->rtm_type);

        when_false_trace(ipv6_read_prefix(dstip, addr, &plen), exit, ERROR, "Invalid DestIPPrefix value");
        rt->rtm_dst_len = plen;
        if(rt->rtm_dst_len != 0) {
            rtnlmsg_addAttr(msg, RTA_DST, addr_len, addr);
        }
        amxc_string_appendf(&trace, "%s ", str_empty(dstip) ? "::/0" : dstip);

        if(!str_empty(srcip)) {
            when_false_trace(ipv6_read_prefix(srcip, addr, &plen), exit, ERROR, "Invalid SourceIPPrefix value");
            rt->rtm_src_len = plen;
            rtnlmsg_addAttr(msg, RTA_SRC, addr_len, addr);
            amxc_string_appendf(&trace, "from %s ", srcip);
        }
    }

    if(!str_empty(nexthop)) {
        when_false_trace(ip_read(af, nexthop, addr), exit, ERROR, "Invalid next hop value");
        for(int i = 0; i < addr_len; i++) {
            if(addr[i] != 0) {
                /* Address different than 0.0.0.0 or :: */
                rtnlmsg_addAttr(msg, RTA_GATEWAY, addr_len, addr);
                amxc_string_appendf(&trace, "via %s ", nexthop);
                break;
            }
        }
    }

    if((action_type != RTM_DELROUTE) && (metric > 0)) {
        /* ForwardingMetric is an int32 which is either -1 (metric not to be used) or a positive integer.
           If it's larger than 0, it can safely be cast to a uint32 which is the data type in Netlink.*/
        rtnlmsg_addAttr(msg, RTA_PRIORITY, sizeof(metric), &metric);
        amxc_string_appendf(&trace, "metric %u ", metric);
    }

    if(mtu > 0) {
        char buf[64];
        struct rtattr* rta = (void*) buf;

        rta->rta_type = RTA_METRICS;
        rta->rta_len = RTA_LENGTH(0);

        rta_addSubAttr(rta, sizeof(buf), RTAX_MTU, sizeof(mtu), &mtu);

        rtnlmsg_addAttr(msg, RTA_METRICS, RTA_PAYLOAD(rta), RTA_DATA(rta));
        amxc_string_appendf(&trace, "mtu %u ", mtu);
    }

    SAH_TRACEZ_INFO(ME, "%s", amxc_string_get(&trace, 0));
    rv = rtnl_send(fd, msg);
    if(rv == 0) {
        rtnlmsg_initialize(msg, msg->buflen, 0, sizeof(struct rtmsg), 0);
        rv = rtnl_response(fd, msg);
    }

exit:
    amxc_string_clean(&trace);
    close(fd);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

amxc_var_t* get_prefixed_parameter_value(const amxc_var_t* data, const cstring_t name) {
    amxc_var_t* res = NULL;
    const cstring_t prefix = GET_CHAR(data, "prefix_");
    amxc_string_t param_name;

    amxc_string_init(&param_name, 0);

    when_null_trace(prefix, exit, ERROR, "Prefix not found");
    when_str_empty_trace(name, exit, ERROR, "Invalid parameter name");

    amxc_string_setf(&param_name, "%s%s", prefix, name);
    res = GET_ARG(data, amxc_string_get(&param_name, 0));

exit:
    amxc_string_clean(&param_name);
    return res;
}

int nl_route_add(const amxc_var_t* data) {
    SAH_TRACEZ_IN(ME);
    int rv = nl_routing_action(data, RTM_NEWROUTE);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

int nl_route_del(const amxc_var_t* data) {
    SAH_TRACEZ_IN(ME);
    int rv = nl_routing_action(data, RTM_DELROUTE);
    SAH_TRACEZ_OUT(ME);
    return rv;
}
