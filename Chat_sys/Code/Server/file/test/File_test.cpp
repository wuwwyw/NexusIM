#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_set>
#include "NexusRPC/Rpc_server.hpp"
#include "file.pb.h"

static bool testMultiFile(Rpc_user &client) {
    auto call = [&client](const std::string &method, const auto &req, auto &rsp) {
        std::string payload;
        nexus_rpc::Rpc_response response;
        if (!req.SerializeToString(&payload)) {
            LOG_ERROR("{} 请求序列化失败", method);
            return false;
        }
        if (!client.Call("file", method, payload, response, 45000)) {
            LOG_ERROR("{} RPC 调用失败", method);
            return false;
        }
        if (response.status() != 0) {
            LOG_ERROR("{} RPC 处理失败: {}", method, response.error_message());
            return false;
        }
        if (!rsp.ParseFromString(response.payload()) || rsp.request_id() != req.request_id()) {
            LOG_ERROR("{} 响应解析失败或请求 ID 不匹配", method);
            return false;
        }
        if (!rsp.success()) {
            LOG_ERROR("{} 失败: {}", method, rsp.errmsg());
            return false;
        }
        return true;
    };

    bite_im::PutMultiFileReq put_req;
    put_req.set_request_id("test-003");
    auto addFile = [&put_req](const std::string &name, const std::string &content) {
        auto *file = put_req.add_file_data();
        file->set_file_name(name);
        file->set_file_content(content);
        file->set_file_size(static_cast<int64_t>(content.size()));
    };
    addFile("hello.txt", "NexusIM 多文件测试\n");
    addFile("binary.bin", std::string("A\0B\xff", 4));
    addFile("empty.txt", "");

    bite_im::PutMultiFileRsp put_rsp;
    if (!call("PutMultiFile", put_req, put_rsp)) {
        return false;
    }
    if (put_rsp.file_info_size() != put_req.file_data_size()) {
        LOG_ERROR("批量上传返回的文件数量不匹配");
        return false;
    }

    bite_im::GetMultiFileReq get_req;
    get_req.set_request_id("test-004");
    std::unordered_set<std::string> ids;
    for (int i = 0; i < put_rsp.file_info_size(); ++i) {
        const auto &info = put_rsp.file_info(i);
        const auto &file = put_req.file_data(i);
        if (info.file_id().empty() || !ids.insert(info.file_id()).second ||
            info.file_name() != file.file_name() || info.file_size() != file.file_size()) {
            LOG_ERROR("上传返回的文件 ID 或元信息异常: {}", file.file_name());
            return false;
        }
        get_req.add_file_id_list(info.file_id());
    }

    bite_im::GetMultiFileRsp get_rsp;
    if (!call("GetMultiFile", get_req, get_rsp)) {
        return false;
    }
    const auto &files = get_rsp.file_data();
    if (get_rsp.file_data_size() != get_req.file_id_list_size()) {
        LOG_ERROR("批量下载返回的文件数量不匹配");
        return false;
    }

    // 下载响应是 map，按上传时返回的 ID 查找，不依赖遍历顺序。
    for (int i = 0; i < get_req.file_id_list_size(); ++i) {
        const auto &id = get_req.file_id_list(i);
        const auto &file = put_req.file_data(i);
        auto it = files.find(id);
        if (it == files.end() || it->second.file_id() != id ||
            it->second.file_content() != file.file_content()) {
            LOG_ERROR("下载文件缺失、ID 或内容不匹配: {} ({})", file.file_name(), id);
            return false;
        }
        LOG_INFO("文件校验通过: {} ({} 字节, ID {})", file.file_name(), file.file_size(), id);
    }
    LOG_INFO("多文件上传和下载测试通过，共 {} 个文件", get_rsp.file_data_size());
    return true;
}

int main() {
    Rpc_user client;
    nexus_rpc::Rpc_response response;
    bite_im::PutSingleFileReq req;
    req.set_request_id("test-001");
    auto data = req.mutable_file_data();
    data->set_file_name("file_test.txt");
    data->set_file_content("hello world");
    data->set_file_size(static_cast<int64_t>(data->file_content().size()));

    std::string payload;
    if (!req.SerializeToString(&payload)) {
        LOG_ERROR("请求序列化失败");
        return 1;
    }
    
    if (!client.Call("file", "PutSingleFile",
                     payload, response, 45000)) {
        LOG_ERROR("RPC 调用失败");
        return 1;
    }

    if (response.status() != 0) {
        LOG_ERROR("RPC 处理失败: {}", response.error_message());
        return 1;
    }

    bite_im::PutSingleFileRsp rsp;
    if (!rsp.ParseFromString(response.payload())) {
        LOG_ERROR("响应反序列化失败");
        return 1;
    }

    if (!rsp.success()) {
        LOG_ERROR("文件管理失败: {}", rsp.errmsg());
        return 1;
    }

    nexus_rpc::Rpc_response response_get;

    std::string id = rsp.file_info().file_id();
    bite_im::GetSingleFileReq req_get;
    req_get.set_request_id("test-002");
    req_get.set_file_id(id);

    std::string payload_get;
    if (!req_get.SerializeToString(&payload_get)) {
        LOG_ERROR("请求序列化失败");
        return 1;
    }

    if (!client.Call("file", "GetSingleFile", 
                payload_get, response_get, 45000)) {
        LOG_ERROR("RPC 调用失败");
        return 1;
    }

    if (response_get.status() != 0) {
        LOG_ERROR("RPC 处理失败: {}", response_get.error_message());
        return 1;
    }

    bite_im::GetSingleFileRsp rsp_get;
    if (!rsp_get.ParseFromString(response_get.payload())) {
        LOG_ERROR("响应反序列化失败");
        return 1;
    }

    rsp_get.ParseFromString(response_get.payload());
    if (!rsp_get.ParseFromString(response_get.payload())) {
        LOG_ERROR("响应反序列化失败");
        return 1;
    }

    if (!rsp_get.success()) {
        LOG_ERROR("文件管理失败: {}", rsp_get.errmsg());
        return 1;
    }

    std::cout << rsp_get.file_data().file_content() << std::endl;
    return testMultiFile(client) ? 0 : 1;
}
