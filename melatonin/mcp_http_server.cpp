#include "mcp_http_server.h"

namespace melatonin
{

McpHttpServer::McpHttpServer (int port)
    : juce::Thread ("McpHttpServer")
    , portNumber (port)
{
    setupRoutes();
    startThread();
}

McpHttpServer::~McpHttpServer()
{
    // httplib stop() is blocking until server loop exits
    httpServer.stop();
    stopThread (2000);
}

void McpHttpServer::setupRoutes()
{
    // Serve the SSE stream endpoint
    httpServer.Get ("/mcp", [this] (const httplib::Request&, httplib::Response& res) {
        res.set_header ("Content-Type", "text/event-stream");
        res.set_header ("Cache-Control", "no-cache");
        res.set_header ("Connection", "keep-alive");

        // Use cpp-httplib's chunked content provider to hold the connection open
        res.set_content_provider ("text/event-stream",
            [this] (size_t /*offset*/, httplib::DataSink& sink) {
                // Register this client securely
                {
                    const juce::ScopedLock sl (clientsMutex);
                    sseClients.push_back (&sink);
                }
                
                // Send an initial connected event
                sink.write ("event: connected\ndata: {\"status\":\"ok\"}\n\n", 37);

                // We must block here to keep the connection open!
                // cpp-httplib expects the provider to block, or return false to close.
                // We'll sleep in a loop, checking if the server is still running.
                while (! threadShouldExit())
                {
                    if (! sink.is_writable()) return false; // Client disconnected
                    juce::Thread::sleep(100);
                }
                
                return false; // Close the stream when destructing
            });
    });

    // Handle incoming JSON-RPC payload requests
    httpServer.Post ("/mcp", [this] (const httplib::Request& req, httplib::Response& res) {
        if (handleJsonRpcRequest)
        {
            auto json = juce::JSON::parse (req.body);
            if (! json.isObject())
            {
                res.status = 400;
                res.set_content ("{\"error\":\"Invalid JSON\"}", "application/json");
                return;
            }

            juce::String method = json.getProperty ("method", "").toString();
            juce::var params = json.getProperty ("params", juce::var());
            
            // Dispatch to the handler (usually synchronously or by returning a promise equivalent)
            juce::String responseJson = handleJsonRpcRequest (method, params);
            
            res.set_content (responseJson.toStdString(), "application/json");
        }
        else
        {
            res.status = 501; // Not implemented
            res.set_content ("{\"error\":\"No handler registered\"}", "application/json");
        }
    });
}

void McpHttpServer::run()
{
    // This call blocks while the server handles requests
    // Using 0.0.0.0 for development, but ideally should be 127.0.0.1 for security
    httpServer.listen ("127.0.0.1", portNumber);
}

void McpHttpServer::sendServerSentEvent (const juce::String& eventType, const juce::String& jsonPayload)
{
    // Format SSE: 
    // event: TYPE\n
    // data: JSON\n\n
    juce::String ssePayload = "event: " + eventType + "\ndata: " + jsonPayload + "\n\n";
    std::string stdPayload = ssePayload.toStdString();
    
    const juce::ScopedLock sl (clientsMutex);
    
    // Iterate nicely and remove disconnected clients
    sseClients.erase(
        std::remove_if(sseClients.begin(), sseClients.end(),
            [&](httplib::DataSink* sink) {
                if (!sink->is_writable()) return true;
                sink->write(stdPayload.c_str(), stdPayload.length());
                return false;
            }),
        sseClients.end());
}

} // namespace melatonin
