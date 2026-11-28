QPC ?= $(if $(filter 1,$(RTOS)),1,0)
RTOS ?= 1
TICK_HZ ?= 1000
BUILD_DIR ?= $(if $(filter 1,$(QPC)),build-lab5,$(if $(filter 1,$(RTOS)),build-lab4,build-poll))
IMAGE ?= kioskguard-build:lab2

.PHONY: image version build clean test coverage sanitize

version:
	python3 tools/stamp_version.py

image:
	docker build -t $(IMAGE) docker

build:
	@docker image inspect "$(IMAGE)" > /dev/null 2>&1 || $(MAKE) image
	docker run --rm -v "$(CURDIR):/workspace" -w /workspace \
		--user "$(shell id -u):$(shell id -g)" $(IMAGE) \
		make -j4 -C firmware QPC=$(QPC) BUILD_DIR=$(BUILD_DIR) RTOS=$(RTOS) TICK_HZ=$(TICK_HZ) MEASURED=$(MEASURED) DIAG=$(DIAG) OS_HEAP=$(OS_HEAP) STACK_WORDS=$(STACK_WORDS) STACK_CHECK=$(STACK_CHECK) all

clean:
	$(MAKE) -C firmware BUILD_DIR=$(BUILD_DIR) clean

test:
	python3 tools/check_structure.py
	$(MAKE) -C tests test
	$(MAKE) -C tests active

coverage:
	$(MAKE) -C tests coverage

sanitize:
	$(MAKE) -C tests sanitize

build-lab3:
	$(MAKE) RTOS=0 MEASURED=1 BUILD_DIR=build-lab3 build
