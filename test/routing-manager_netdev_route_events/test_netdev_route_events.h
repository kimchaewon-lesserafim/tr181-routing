#ifndef __TEST_NETDEV_ROUTE_EVENTS_H__
#define __TEST_NETDEV_ROUTE_EVENTS_H__

int test_group_setup(void** state);
int test_group_teardown(void** state);

int netdev_event_test_setup(void** state);
int netdev_event_test_teardown(void** state);

void test_startup_subscribes_on_route_events(void** state);
void test_stop_unsubscribes_from_route_events(void** state);
void test_if_ipv4_forwarding_gets_added_after_netdev_added_event(void** state);
void test_ipv4_forwarding_add_data_matches_input(void** state);
void test_if_ipv4_forwarding_gets_deleted_after_netdev_remove_event(void** state);
void test_netdev_route_event_mapping_add_two_remove_first(void** state);
void test_netdev_route_event_mapping_add_two_with_same_index_and_object(void** state);
void test_netdev_route_event_mapping_add_two_with_same_index_and_different_object(void** state);
void test_if_ipv6_forwarding_gets_added_after_netdev_added_event(void** state);
void test_if_ipv6_forwarding_gets_deleted_after_netdev_remove_event(void** state);

#endif // __TEST_NETDEV_ROUTE_EVENTS_H__

