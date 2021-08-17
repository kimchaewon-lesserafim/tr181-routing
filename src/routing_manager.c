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
#include "routing_manager.h"
#include "subscription_manager.h"
#include "dm_interface.h"
#include "netdev_integration.h"

#include <amxo/amxo_types.h>

#include <stddef.h>

#define DEFAULT_TIME_OUT 5
#define DEFAULT_ROUTING_TABLE "main"

static routing_manager_t routing_manager;
static routing_manager_app_t app;

static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser);
static rmi_return_code_t init_default_routing_table(void);
static rmi_return_code_t add_routing_instance(const char* router_name);

rmi_return_code_t routing_manager_init(void) {
    rmi_return_code_t rc = rmi_error;

    subscription_manager_init(&routing_manager.subscription_manager);

    when_false_l((rc = ipv4_routes_init(&routing_manager.ipv4_routes)) == rmi_ok,
                 exit,
                 "IPv4Routes initialization failed");

    when_false_l((rc = ipv6_routes_init(&routing_manager.ipv6_routes)) == rmi_ok,
                 exit,
                 "IPv6Routes initialization failed");

    when_failed(init_default_routing_table(), exit);

    when_false_l((rc = netdev_subscribe_events(&routing_manager)) == rmi_ok,
                 exit,
                 "Failed to subscribe for NetDev evnets");

    when_false_l((rc = ipv4_routes_initial_route_population(&routing_manager.ipv4_routes)) == rmi_ok,
                 exit,
                 "Unable to populate initial IPv4 forwarding");

    when_false_l((rc = ipv6_routes_initial_route_population(&routing_manager.ipv6_routes)) == rmi_ok,
                 exit,
                 "Unable to populate initial IPv4 forwarding");

exit:
    return rc;
}

void routing_manager_cleanup(void) {
    subscription_manager_cleanup(&routing_manager.subscription_manager);
    ipv4_routes_cleanup(&routing_manager.ipv4_routes);
    ipv6_routes_cleanup(&routing_manager.ipv6_routes);
}


amxd_dm_t* PRIVATE routing_manager_get_dm(void) {
    return app.dm;
}

amxo_parser_t* PRIVATE routing_manager_get_parser(void) {
    return app.parser;
}

amxb_bus_ctx_t* PRIVATE routing_manager_get_context(void) {
    return app.context;
}

int _routing_manager_main(int reason, amxd_dm_t* dm, amxo_parser_t* parser) {
    int retval = 0;

    switch(reason) {
    case AMXO_START:
        app.dm = dm;
        app.parser = parser;
        app.context = resolve_context(parser);
        if((retval = routing_manager_init()) != 0) {
            routing_manager_cleanup();
        }
        break;
    case AMXO_STOP:
        routing_manager_cleanup();
        app.parser = NULL;
        app.dm = NULL;
        break;
    }

    return retval;
}

static amxb_bus_ctx_t* resolve_context(amxo_parser_t* parser) {
    amxo_connection_t* context = NULL;

    amxc_llist_iterate(it, parser->connections) {
        context = amxc_llist_it_get_data(it, amxo_connection_t, it);
        when_not_null(context, exit);
    }

exit:
    return NULL != context ? (amxb_bus_ctx_t*) context->priv : NULL;
}

static rmi_return_code_t add_routing_instance(const char* router_name) {

    if(router_init(router_name) != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to create routing instance %s to add to Router LUT", router_name);
        return rmi_error;
    }

    return rmi_ok;
}

static rmi_return_code_t init_default_routing_table(void) {
    // Main routing table is always present, so init self one as such
    rmi_return_code_t rc = add_routing_instance(DEFAULT_ROUTING_TABLE);
    if(rmi_ok != rc) {
        SAH_TRACEZ_ERROR(ME, "Failed to initialize routing manager data model");
    }
    return rc;
}