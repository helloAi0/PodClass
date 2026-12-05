// fake_http_client.hpp - IHttpClient test double: records requests, returns
// scripted responses. No network, no API keys.
#pragma once

#include <deque>
#include <vector>

#include "providers/http_client.hpp"

namespace podclass::testing {

class FakeHttpClient final : public providers::IHttpClient {
public:
    void push_response(int status, std::string body) {
        scripted_.push_back(providers::HttpResponse{status, std::move(body)});
    }
    void push_error(Error error) { scripted_.push_back(std::move(error)); }

    Result<providers::HttpResponse> send(const providers::HttpRequest& request,
                                         std::stop_token /*token*/) override {
        requests.push_back(request);
        if (scripted_.empty()) {
            return Error{ErrorCode::Internal, "FakeHttpClient: no scripted response"};
        }
        auto next = std::move(scripted_.front());
        scripted_.pop_front();
        return next;
    }

    std::vector<providers::HttpRequest> requests;  // every request received, in order

private:
    std::deque<Result<providers::HttpResponse>> scripted_;
};

}  // namespace podclass::testing
