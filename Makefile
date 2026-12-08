.PHONY: prepare run

prepare:
	cmake --preset debug
	cmake --build --preset debug

run: prepare
	./build-debug/jay-app
