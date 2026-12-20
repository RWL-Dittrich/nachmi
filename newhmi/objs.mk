# The objects and binary of nachmi-hmi for build.sh (car) and build-host.sh (laptop): each source file is compiled on
# its own, in parallel, and only when it, a header it includes, or the build script changed (before 2026-11-13 every
# build compiled all files in one compiler run: 35-40 s; now ~6 s in full, ~3 s after one changed file).
# Run from newhmi/:  make -f objs.mk -j16 OBJ=<object dir> BIN=<binary> CXX=<compiler> CXXFLAGS=... LDFLAGS=...
#                    MOC=<moc> MOCFLAGS=... DEPS="<files whose change rebuilds everything>"
SRC := $(shell find src -name '*.cpp')
HDR := $(shell grep -rl Q_OBJECT src --include=*.h)
OBJS := $(patsubst %.cpp,$(OBJ)/%.o,$(notdir $(SRC))) $(patsubst %.h,$(OBJ)/moc_%.o,$(notdir $(HDR)))
vpath %.cpp $(sort $(dir $(SRC)))
vpath %.h $(sort $(dir $(HDR)))

$(BIN): $(OBJS)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS)
# an object whose source is gone (file removed or renamed) must not be linked: only $(OBJS) are
$(OBJ)/moc_%.cpp: %.h $(DEPS) | $(OBJ)
	$(MOC) $(MOCFLAGS) $< -o $@
$(OBJ)/moc_%.o: $(OBJ)/moc_%.cpp
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(OBJ)/%.o: %.cpp $(DEPS) | $(OBJ)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(OBJ):
	mkdir -p $@
.SECONDARY:
-include $(OBJS:.o=.d)
