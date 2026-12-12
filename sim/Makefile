# Host build of the sketch: the firmware sources compiled for Linux against sim/shim.
#   make BOARD=c3|es3c28p [COVERAGE=1] [SANITIZE=1] [BUILD=dir]
# ARDUINO_CORE: cores/esp32 of the ESP32 Arduino core 2.0.12 (String, Print, Stream are taken from it)
# ARDUINO_LIBS: Arduino libraries folder with TFT_eSPI and ArduinoJson
ARDUINO_CORE ?= $(HOME)/.arduino15/packages/esp32/hardware/esp32/2.0.12/cores/esp32
ARDUINO_LIBS ?= $(HOME)/Arduino/libraries
BOARD ?= es3c28p
BUILD ?= build/$(BOARD)
SK := ../Sulphon

ifeq ($(BOARD),c3)
  BOARD_FLAGS := -DSULPHON_BOARD=1 -include $(SK)/User_Setup.h
else ifeq ($(BOARD),es3c28p)
  BOARD_FLAGS := -DSULPHON_BOARD=2 -include $(SK)/User_Setup_ES3C28P.h
else
  $(error BOARD must be c3 or es3c28p)
endif
ifeq ($(COVERAGE),1)
  OPT := -O0 --coverage
else ifeq ($(SANITIZE),1)
  OPT := -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
else
  OPT := -O1
endif
# -fno-pie / -no-pie: TFT_eSPI keeps font table pointers in 32-bit words, so all data must sit below 4 GB
CXXFLAGS := -std=gnu++17 -g -w -fpermissive -fno-pie $(OPT) -Ishim -I$(BUILD)/core -I$(ARDUINO_LIBS)/TFT_eSPI \
            -I$(ARDUINO_LIBS)/ArduinoJson/src -DUSER_SETUP_LOADED -DSULPHON_SIM=1 $(BOARD_FLAGS)
CORE_FILES := WString.h WString.cpp Print.h Print.cpp Printable.h Stream.h Stream.cpp IPAddress.h IPAddress.cpp pgmspace.h stdlib_noniso.h stdlib_noniso.c
OBJS := $(BUILD)/main.o $(BUILD)/sim.o $(BUILD)/tft.o $(BUILD)/WString.o $(BUILD)/Print.o $(BUILD)/Stream.o $(BUILD)/IPAddress.o $(BUILD)/noniso.o

all: $(BUILD)/sulphon-sim

$(BUILD)/core/.stamp:
	mkdir -p $(BUILD)/core
	cd $(ARDUINO_CORE) && cp $(CORE_FILES) $(abspath $(BUILD))/core/
	touch $@

$(BUILD)/main.o: main.cpp tests.h shim/sim.h $(wildcard $(SK)/*.h) $(SK)/Sulphon.ino $(BUILD)/core/.stamp
	$(CXX) $(CXXFLAGS) -x c++ -c main.cpp -o $@
$(BUILD)/sim.o: shim/sim.cpp shim/sim.h $(BUILD)/core/.stamp
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/tft.o: $(BUILD)/core/.stamp
	$(CXX) $(CXXFLAGS) -O1 -fno-profile-arcs -fno-test-coverage -c $(ARDUINO_LIBS)/TFT_eSPI/TFT_eSPI.cpp -o $@
$(BUILD)/%.o: $(BUILD)/core/.stamp
	$(CXX) $(CXXFLAGS) -fno-profile-arcs -fno-test-coverage -c $(BUILD)/core/$*.cpp -o $@
$(BUILD)/noniso.o: $(BUILD)/core/.stamp
	$(CC) -w -Ishim -I$(BUILD)/core -c $(BUILD)/core/stdlib_noniso.c -o $@

$(BUILD)/sulphon-sim: $(OBJS)
	$(CXX) -no-pie $(OPT) $(OBJS) -o $@ -Wl,--wrap=time,--wrap=gettimeofday,--wrap=settimeofday

clean:
	rm -rf build
.PHONY: all clean
