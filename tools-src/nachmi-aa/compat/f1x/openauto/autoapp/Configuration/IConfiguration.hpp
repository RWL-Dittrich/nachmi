// openauto's AndroidAutoEntity takes a configuration it never reads; nachmi-aa's settings live in src/main.cpp.
#pragma once
#include <memory>

namespace f1x::openauto::autoapp::configuration {
class IConfiguration {
public:
    typedef std::shared_ptr<IConfiguration> Pointer;
    virtual ~IConfiguration() = default;
};
}
