#include "../../../Code/Server/common/Config.hpp"
#include <string>
#include <memory> // std::auto_ptr
#include <cstdlib> // std::exit
#include <iostream>
#include <odb/database.hxx>
#include <odb/mysql/database.hxx>
#include "Student.hxx"
#include "Student-odb.hxx"
#include <gflags/gflags.h>

DEFINE_string(host, ODB_HOST, "address");
DEFINE_int32(port, 3306, "port");
DEFINE_string(db, ODB_DB, "database");
DEFINE_string(user, ODB_USER, "user");
DEFINE_string(pswd, "", "password override");
DEFINE_string(cest, "utf-8", "character");
DEFINE_int32(max_pool, 3, "max_pool_num");

class MysqlClient {
public:
    static std::shared_ptr<odb::database> create(
        const std::string& user,
        const std::string& passwd,
        const std::string& db_name,
        const std::string& host,
        int port,
        size_t conn_pool_count
    ) {
        //初始化连接池
        std::unique_ptr<odb::mysql::connection_factory> pool(
            new odb::mysql::connection_pool_factory(conn_pool_count)
        );

        //构造 mysql 操作句柄
        std::shared_ptr<odb::database> db(
            new odb::mysql::database(
                user.c_str(), passwd.c_str(), db_name.c_str(),
                host.c_str(), port, 0, "utf8", 0, std::move(pool)
            )
        );
        return db;
    }

    //开始事务，并返回事务对象
    static std::shared_ptr<odb::transaction> transaction(
        const std::shared_ptr<odb::database> &db
    ) {
        return std::make_shared<odb::transaction>(db->begin());
    }

    //通过事务对象提交事务
    static void commit(const std::shared_ptr<odb::transaction> &t) {
        return t->commit();
    }

    //通过事务对象回滚事务
    static void rollback(const std::shared_ptr<odb::transaction> &t) {
        return t->rollback();
    }

};


class StudentDao {
public:
    StudentDao(
        const std::string& user,
        const std::string& passwd,
        const std::string& db_name,
        const std::string& host,
        int port,
        size_t conn_pool_count
    ) : _db(MysqlClient::create(user, passwd, db_name, host, port, conn_pool_count)) {}

    void append(Student& stu) {
        try {
            auto t = MysqlClient::transaction(_db);
            _db->persist(stu);
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
    }

    void update(const Student& stu) {
        try{
            auto t = MysqlClient::transaction(_db);
            _db->update(stu);
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
    }

    void remove(const std::string &name) {
        try{
            auto t = MysqlClient::transaction(_db);
            typedef odb::query<Student> query;
            _db->erase_query<Student>(query::name == name);
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
    }

    std::vector<std::string> select(int n) {
        std::vector<std::string> res;
        try{
            auto t = MysqlClient::transaction(_db);
            typedef odb::query<all_name> query;
            typedef odb::result<all_name> result;
            std::string cond = "order by age desc limit ";
            cond += std::to_string(n);
            result r(_db->query<all_name>(cond));

            for (auto i(r.begin()); i != r.end(); ++i) {
                res.push_back(i->_name);
            }
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
        return res;
    }
private:
    std::shared_ptr<odb::database> _db;
};


class ClassesDao {
public:
    ClassesDao(
        const std::string& user,
        const std::string& passwd,
        const std::string& db_name,
        const std::string& host,
        int port,
        size_t conn_pool_count
    ) : _db(MysqlClient::create(user, passwd, db_name, host, port, conn_pool_count)) {}

    void append(const std::string &desc) {
        Classes c(desc);
        try{
            auto t = MysqlClient::transaction(_db);
            _db->persist(c);
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
    }

    void remove(const std::string &name) {
        try{
            auto t = MysqlClient::transaction(_db);
            typedef odb::query<Student> query;
            _db->erase_query<Student>(query::name == name);
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
    }

    std::vector<Student_Class> select(unsigned long id) {
        std::vector<Student_Class> res;
        try{
            auto t = MysqlClient::transaction(_db);
            typedef odb::query<Student_Class> query;
            typedef odb::result<Student_Class> result;
            std::string cond = "Classes.id=" + std::to_string(id);
            result r(_db->query<Student_Class>(cond));

            for (auto i(r.begin()); i != r.end(); ++i) {
                res.push_back(*i);
            }
            MysqlClient::commit(t);
        } catch(std::exception &e) {
            std::cout << e.what() << std::endl;
        }
        return res;
    }

private:
    std::shared_ptr<odb::database> _db;
};


int main(int argc, char *argv[]) {
    gflags::ParseCommandLineFlags(&argc, &argv, true);

    Student stu1(1,"张三", 14, 1);
    Student stu2(2,"李四", 15, 1);
    Student stu3(3,"王五", 12, 2);
    Student stu4(4,"赵六", 13, 2);
    Student stu5(5,"刘七", 14,3);
    StudentDao student_tb(
        FLAGS_user, FLAGS_pswd.empty() ? ODB_PSWD : FLAGS_pswd,
        FLAGS_db, FLAGS_host,
        FLAGS_port, FLAGS_max_pool
    );
    student_tb.append(stu1);
    student_tb.append(stu2);
    student_tb.append(stu3);
    student_tb.append(stu4);
    student_tb.append(stu5);
    stu4.Age(16);
    student_tb.update(stu4);

    auto res1 = student_tb.select(3);
    for (auto r : res1) {
        std::cout << r << std::endl;
    }

    ClassesDao classes_tb(
        FLAGS_user, FLAGS_pswd.empty() ? ODB_PSWD : FLAGS_pswd,
        FLAGS_db, FLAGS_host,
        FLAGS_port, FLAGS_max_pool
    );
    classes_tb.append("一年级一班");
    classes_tb.append("一年级二班");
    auto res2 = classes_tb.select(1);
    for (auto r : res2) {
        std::cout << r._name << "\t" << r._class_name << std::endl;
    }
    return 0;
}