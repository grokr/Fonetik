# Build for the 2026 port. (The original was a Visual Studio 2008 DLL project.)
CXX      ?= clang++
CXXFLAGS ?= -std=c++17 -D_DOUBLE -DBENCHMARK_TESTING_MODE -O2 -Wall -Wno-sign-compare -Wno-unused-variable -Wno-unused-private-field
# Not part of the port's build:
#  dllmain.cpp                        Windows DLL entry point (the port builds a static library + CLI)
#  MetaphoneIndex/MetaphoneBuilder    need Lawrence Philips's Double Metaphone (metaphone.h), which is not in this repository
EXCLUDE  := dllmain.cpp MetaphoneIndex.cpp MetaphoneBuilder.cpp
SRCS     := $(filter-out $(EXCLUDE),$(wildcard *.cpp))
OBJS     := $(SRCS:%.cpp=build/%.o)

all: build/fonetik

build/%.o: %.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

build/fonetik: $(OBJS)
	$(CXX) $(CXXFLAGS) $^ -o $@

# tuned: checks live settings against freshly built engines (see tools/live_settings_test.cpp)
build/live_settings_test: tools/live_settings_test.cpp $(filter-out build/spellr_main.o,$(OBJS))
	$(CXX) $(CXXFLAGS) $^ -o $@

live-test: build/live_settings_test
	rm -rf build/live_data && mkdir -p build/live_data
	for i in 0 1 2 3 4 5 6 7; do mkdir -p build/live_data/$$i/output build/live_data/$$i/users; \
	  cp -R data/config data/ini data/tests build/live_data/$$i/; cp data/users/default.ini build/live_data/$$i/users/; done
	pids=; for i in 0 1 2 3 4 5 6 7; do build/live_settings_test build/live_data/$$i 40 $$i 8 & pids="$$pids $$!"; done; \
	  bad=0; for p in $$pids; do wait $$p || bad=1; done; exit $$bad

# checks learning from the user's corrections; works on a copy of data/
build/personal_learning_test: tools/personal_learning_test.cpp $(filter-out build/spellr_main.o,$(OBJS))
	$(CXX) $(CXXFLAGS) $^ -o $@

# checks that the engine and tools/train_context.py agree (needs the corpus, see tools/github_typos.py)
context-test: build/fonetik
	python3 tools/train_context.py --compare

learning-test: build/personal_learning_test
	rm -rf build/learning_data && mkdir -p build/learning_data/output
	cp -R data/config data/ini data/users data/tests build/learning_data/
	build/personal_learning_test build/learning_data

# learns which groups of letters people mix up; run it through tools/train_slips.py
build/train_slips: tools/train_slips.cpp build/SlipPatterns.o build/NoisyChannel.o build/AutoFix.o
	$(CXX) $(CXXFLAGS) $^ -o $@

clean:
	rm -rf build

.PHONY: all clean live-test learning-test context-test

-include $(OBJS:.o=.d)
