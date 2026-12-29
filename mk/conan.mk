CONAN_HOME_DIR := $(abspath $(BUILD_DIR)/conan-home)
CONAN := CONAN_HOME="$(CONAN_HOME_DIR)" conan
CONAN_INSTALL := $(CONAN) install . --build=missing -s compiler.cppstd=26
MORPHEUS_VERSION := $(shell sed -n 's/^MORPHEUS_VERSION = "\([^"]*\)"/\1/p' conanfile.py)

.PHONY: .conan
.conan:
	install -Dm644 conan/settings_user.yml "$(CONAN_HOME_DIR)/settings_user.yml"
	$(CONAN) profile detect --force
	$(CONAN) export conan/recipes/morpheus --version=$(MORPHEUS_VERSION)
