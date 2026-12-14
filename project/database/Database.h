#pragma once

#include <string>

struct sqlite3;

class Database {
private:
	sqlite3* connection;
public:
    enum class TransactionMode {
        Read,
        Write
    };

    class Transaction {
    public:
        Transaction(Database& database, TransactionMode mode);
        ~Transaction();

        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;

        void commit();

    private:
        Database& database;
        bool committed = false;
    };

	Database(const std::string& path);
	~Database();
	// Запрещаем копирование соединения
	Database(const Database&) = delete;
	Database& operator=(const Database&) = delete;
	sqlite3* getConnection() const;
};
