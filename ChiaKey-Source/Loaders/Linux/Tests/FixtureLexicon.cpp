// Writes a tiny V2 lexicon (lexicon.db + bigrams.ckb, paired) so the host can
// be tested without a release lexicon.
#include <sqlite3.h>

#include "FixtureLexicon.h"

#include <cstdio>
#include <string>

#include "BigramStoreWriter.h"
#include "Mandarin.h"

namespace ChiaKeyLinux {

namespace {

std::string Q(const char* composed) {
  return Formosa::Mandarin::BopomofoSyllable::FromComposedString(composed)
      .absoluteOrderString();
}

std::string Quote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    out += c;
    if (c == '\'') out += '\'';
  }
  return out + "'";
}

}  // namespace

bool WriteFixtureLexicon(const std::string& dir, std::string* error) {
  auto fail = [&](const std::string& message) {
    if (error) *error = message;
    return false;
  };
  const std::string pairing = "0123456789abcdef";
  static const char digits[] = "0123456789abcdef";
  std::string pairingHex;
  for (unsigned char c : pairing) {
    pairingHex += digits[c >> 4];
    pairingHex += digits[c & 15];
  }

  const std::string ni = Q("ㄋㄧˇ"), hao = Q("ㄏㄠˇ"), hao4 = Q("ㄏㄠˋ"),
                    shi = Q("ㄕˋ");
  struct Row { std::string q, text; double p; };
  const Row rows[] = {
      {ni, "你", -2.0},      {ni, "妳", -3.0},       {ni, "擬", -3.5},
      {ni, "𠇍", -6.0},  // outside the BMP: tests the JNI UTF-16 conversion
      {hao, "好", -2.0},     {hao, "郝", -4.0},      {hao4, "號", -3.0},
      {ni + hao, "你好", -2.5}, {shi, "是", -2.0},     {shi, "事", -2.6},
  };
  std::string sql =
      "CREATE TABLE cooked_information (key, value);"
      "CREATE TABLE prepopulated_service_data (key, value);"
      "CREATE TABLE unigrams (qstring, current, probability, backoff);"
      "CREATE TABLE chiaki_db_metadata (key, value);"
      "CREATE TABLE parameters (key, value);"
      "INSERT INTO chiaki_db_metadata VALUES ('schema_version', '2');"
      "INSERT INTO chiaki_db_metadata VALUES ('pairing_id', '" + pairingHex + "');";
  for (const Row& r : rows)
    sql += "INSERT INTO unigrams VALUES (" + Quote(r.q) + ", " + Quote(r.text) +
           ", " + std::to_string(r.p) + ", 0.0);";

  sqlite3* db = nullptr;
  std::remove((dir + "/lexicon.db").c_str());
  if (sqlite3_open((dir + "/lexicon.db").c_str(), &db) != SQLITE_OK ||
      sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK) {
    const std::string message = std::string("lexicon.db: ") + sqlite3_errmsg(db);
    sqlite3_close(db);
    return fail(message);
  }
  sqlite3_close(db);

  Manjusri::BigramStoreWriter writer;
  writer.addEntry(ni, "你");
  writer.addEntry(hao, "好");
  std::string writeError;
  if (!writer.addRow(ni, "你", hao, "好", -0.5) ||
      !writer.write(dir + "/bigrams.ckb", pairing, &writeError)) {
    return fail("bigrams.ckb: " + writeError);
  }
  return true;
}

}  // namespace ChiaKeyLinux
