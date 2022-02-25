#!/bin/sh
ulimit -c unlimited
name="routing-manager"

case $1 in
    start|boot)
	${name} &
        ;;
    stop|shutdown)
        if [ -f /var/run/${name}.pid ]; then
            kill `cat /var/run/${name}.pid`
        else
            killall ${name}
	fi
        ;;
    restart)
        $0 stop
        $0 start
        ;;
    *)
        echo "Usage : $0 [start|boot|stop|shutdown|restart]"
        ;;
esac

