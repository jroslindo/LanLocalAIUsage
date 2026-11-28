#include "local_ai/grpc_service.h"
#include "local_ai/ollama_provider.h"

#include <grpcpp/grpcpp.h>

#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>

int main(int argc, char* argv[]) {
    const std::string listen_address = argc > 1 ? argv[1] : "127.0.0.1:50051";

    local_ai::OllamaConfig ollama_config;
    if (argc > 2) {
        ollama_config.model = argv[2];
    }

    local_ai::SessionManager sessions;
    local_ai::OllamaProvider provider{std::move(ollama_config)};
    local_ai::TaskManager tasks{sessions, provider};
    local_ai::GrpcService service{sessions, tasks};

    ::grpc::ServerBuilder builder;
    int selected_port = 0;
    builder.AddListeningPort(
        listen_address, ::grpc::InsecureServerCredentials(), &selected_port);
    builder.RegisterService(&service);

    std::unique_ptr<::grpc::Server> server = builder.BuildAndStart();
    if (!server || selected_port == 0) {
        std::cerr << "Could not start gRPC server on " << listen_address << ".\n";
        return EXIT_FAILURE;
    }

    std::cout << "Local AI gRPC server listening on " << listen_address
              << " using Ollama model " << provider.model() << ".\n"
              << "Press Ctrl+C to stop the server.\n";
    server->Wait();
    return EXIT_SUCCESS;
}
