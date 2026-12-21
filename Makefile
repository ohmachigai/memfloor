CXXFLAGS ?= -O2 -Wall -Wextra -pedantic
BUILD = $(CXX) $(CXXFLAGS) -std=c++11 -pthread

memfloor: memfloor.cpp
	$(BUILD) $< -o $@

test: memfloor
	$(BUILD) test.cpp -o unit
	./unit
	$(BUILD) -DTEST_INPUT memfloor.cpp -o fixture-daemon
	python3 test.py

install: memfloor
	install -d /usr/local/bin /etc/systemd/system
	install -m755 memfloor /usr/local/bin/memfloor.new
	mv -f /usr/local/bin/memfloor.new /usr/local/bin/memfloor
	install -m644 memfloor.service /etc/systemd/system/
	systemctl daemon-reload
	systemctl enable memfloor.service
	systemctl restart memfloor.service
	systemctl is-active memfloor.service

uninstall:
	systemctl disable --now memfloor.service
	rm -f /usr/local/bin/memfloor /etc/systemd/system/memfloor.service
	systemctl daemon-reload

clean:
	rm -f memfloor unit fixture-daemon

.PHONY: test install uninstall clean
