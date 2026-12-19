#pragma once
#include <string>
#include <cstddef> // std::size_t
#include <boost/date_time/posix_time/posix_time.hpp>
#include <odb/core.hxx>
#include <odb/nullable.hxx>

#pragma db object
class Student {
public:
    Student() = default;
    Student(
        unsigned long sn, 
        const std::string &name, 
        unsigned short age, 
        unsigned long class_id
    ) : _sn(sn), _name(name), _age(age), _class_id(class_id) {}

    void Sn(unsigned long sn) { _sn = sn; }
    unsigned long Sn() {
        return _sn;
    }

    void Name(const std::string &name) { _name = name; }
    std::string Name() {
        return _name;
    }

    void Age(unsigned short age) { _age = age; }
    odb::nullable<unsigned short> Age() {
        return _age;
    }

    void Class_id(unsigned long class_id) { _class_id = class_id; }
    unsigned long Class_id() {
        return _class_id;
    }

private:
    friend class odb::access;

    #pragma db id auto
    unsigned long _id;
    #pragma db unique
    unsigned long _sn;
    std::string _name;
    odb::nullable<unsigned short> _age;
    #pragma db index
    unsigned long _class_id;
};

#pragma db object
class Classes {
public:
    Classes() = default;
    Classes(const std::string &name) : _name(name) {}

    void Name(const std::string &name) { _name = name; }
    std::string Name() {
        return _name;
    }

private:
    friend class odb::access;

    #pragma db id auto
    unsigned long _id;
    std::string _name;
};

#pragma db view object(Student)\
                object(Classes : Student::_class_id == Classes::_id)\
                query((?))

struct Student_Class {
    #pragma db column (Student::_id)
    unsigned long _id;
    #pragma db column (Student::_sn)
    unsigned long _sn;
    #pragma db column (Student::_name)
    std::string _name;
    #pragma db column (Student::_age)
    odb::nullable<unsigned short> _age;
    #pragma db column (Classes::_name)
    std::string _class_name;
};

#pragma db view query("select name from Student " + (?))
struct all_name {
    std::string _name;
};
