#include "file.pb.h"
#include "base.pb.h"
#include "NexusRPC/Rpc_server.hpp"
#include "Logger.hpp"
#include "Config.hpp"
#include "FileUtil.hpp"

class FileServer {
public:
    FileServer(
        const std::string &host, 
        uint64_t port, 
        const std::string &instance_id,
        const std::string &storage_path = STORAGEPATH
    ) : _server(host, port, prefix + "file/" + instance_id), _storage_path(storage_path) {
        std::error_code ec;
        std::filesystem::create_directories(_storage_path, ec);
        if (ec) {
            throw std::runtime_error("文件存储目录创建失败");
        }

        auto reg = [this] (const std::string &name, auto func) {
            if (!_server.register_method(
                        "file", 
                        name, 
                        [this, func] (const std::string& payload, nexus_rpc::Rpc_response& response) {
                           (this->*func)(payload, response);
                    }
                )
            ) {
                throw std::runtime_error(name + " 注册失败");
            }
        };

        reg("GetSingleFile", &FileServer::GetSingleFile);
        reg("GetMultiFile", &FileServer::GetMultiFile);
        reg("PutSingleFile", &FileServer::PutSingleFile);
        reg("PutMultiFile", &FileServer::PutMultiFile);
    }

    ~FileServer() {
        _server.request_stop();
    }

    void start() {
        _server.loop();
    }

private:
    void GetSingleFile(const std::string &payload, nexus_rpc::Rpc_response &response) {
        bite_im::GetSingleFileReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 GetSingleFileReq");
            return ;
        }

        bite_im::GetSingleFileRsp rsp;
        rsp.set_request_id(req.request_id());
        std::string id = req.file_id();
        std::string file_path = _storage_path + "/" + id;
        std::string text;

        if (!FileUtil::isValidFileId(id)) {
            rsp.set_success(false);
            rsp.set_errmsg("非法文件 ID");
        } else if (FileUtil::readFile(file_path, text)) {
            rsp.set_success(true);
            auto data = rsp.mutable_file_data();
            data->set_file_id(id);
            data->set_file_content(std::move(text));
        } else {
            rsp.set_success(false);
            rsp.set_errmsg("读取失败");
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 GetSingleFileRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void GetMultiFile(const std::string &payload, nexus_rpc::Rpc_response &response) {
        bite_im::GetMultiFileReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 GetMultiFileReq");
            return ;
        }

        bite_im::GetMultiFileRsp rsp;
        rsp.set_request_id(req.request_id());
        auto files = rsp.mutable_file_data();
        rsp.set_success(true);
        for (const auto &id : req.file_id_list()) {
            if (!FileUtil::isValidFileId(id)) {
                rsp.set_success(false);
                rsp.set_errmsg("非法文件 ID");
                break;
            }

            std::string file_path = _storage_path + "/" + id;
            std::string text;

            if (!FileUtil::readFile(file_path, text)) {
                rsp.set_success(false);
                rsp.set_errmsg("文件读取失败: " + id);
                break;
            }

            auto &data = (*files)[id];
            data.set_file_id(id);
            data.set_file_content(std::move(text));
        }

        if (!rsp.success()) {
            rsp.clear_file_data();
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 GetMultiFileRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void PutSingleFile(const std::string &payload, nexus_rpc::Rpc_response &response) {
        bite_im::PutSingleFileReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 PutSingleFileReq");
            return ;
        }

        bite_im::PutSingleFileRsp rsp;
        rsp.set_request_id(req.request_id());
        std::string id = FileUtil::generateFileId();
        std::string file_path = _storage_path + "/" + id;
        const auto &file = req.mutable_file_data();
        const std::string &text = file->file_content();

        if (!FileUtil::writeFile(file_path, text)) {
            rsp.set_success(false);
            rsp.set_errmsg("上传文件失败");
        } else {
            rsp.set_success(true);
            auto data = rsp.mutable_file_info();
            data->set_file_name(file->file_name());
            data->set_file_size(static_cast<int64_t>(text.size()));
            data->set_file_id(id);
        }
        
        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 PutSingleFileRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void PutMultiFile(const std::string &payload, nexus_rpc::Rpc_response &response) {
        bite_im::PutMultiFileReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 PutMultiFileReq");
            return ;
        }

        bite_im::PutMultiFileRsp rsp;
        rsp.set_request_id(req.request_id());
        rsp.set_success(true);
        for (const auto &file : req.file_data()) {
            std::string id = FileUtil::generateFileId();
            std::string file_path = _storage_path + "/" + id;
            const std::string &text = file.file_content();

            if (!FileUtil::writeFile(file_path, text)) {
                rsp.set_success(false);
                rsp.set_errmsg("上传文件失败");
                break;
            }

            rsp.set_success(true);
            auto data = rsp.add_file_info();
            data->set_file_name(file.file_name());
            data->set_file_size(static_cast<int64_t>(text.size()));
            data->set_file_id(id);
        }

        if (!rsp.success()) {
            for (const auto &info : rsp.file_info()) {
                std::string file_path = _storage_path + "/" + info.file_id();
                std::error_code ec;
                std::filesystem::remove(file_path, ec);

                if (ec) {
                    LOG_ERROR("回滚文件失败: {}", info.file_name());
                }
            }

            rsp.clear_file_info();
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 PutMultiFileRsp 失败");
            return ;
        }
        response.set_status(0);
    }

private:
    std::string _storage_path;
    Rpc_server _server;
};
