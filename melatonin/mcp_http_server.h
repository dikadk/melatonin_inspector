#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_core/juce_core.h>

#define CPPHTTPLIB_NO_EXCEPTIONS

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal"
#pragma GCC diagnostic ignored "-Wswitch-enum"
#endif

#include "httplib.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace melatonin
{

class McpHttpServer : public juce::Thread
{
public:
    McpHttpServer (int port = 8080);
    ~McpHttpServer() override;

    void run() override;
    
    // Broadcasts an SSE message to any connected MCP client
    void sendServerSentEvent (const juce::String& eventType, const juce::String& jsonPayload);

    // Callbacks that the MelatoninInspector can hook into to fulfill tool requests
    std::function<juce::String(const juce::String& methodName, const juce::var& arguments)> handleJsonRpcRequest;

private:
    int portNumber;
    httplib::Server httpServer;
    
    // To feed SSE streams
    std::vector<httplib::DataSink*> sseClients;
    juce::CriticalSection clientsMutex;

    void setupRoutes();
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpHttpServer)
};

} // namespace melatonin
