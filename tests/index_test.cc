// Secondary-index tests.
#include "testutil.h"

namespace celltnx::test {
namespace {

// people(name, email, age) with a unique index on email and a non-unique
// index on age.
constexpr int kAge = kWallet;

Schema PeopleSchema() {
  return Schema{
      .name = "people",
      .cols = {"name", "email", "age"},
      .indexes = {
          Index{.name = "email",
                .cols = Col(kEmail),
                .unique = true,
                .key =
                    [](Row r, std::string *out) {
                      if (r[kEmail].null()) {
                        keys::AppendNull(*out);
                        return false;
                      }
                      keys::AppendInt(*out, r[kEmail].i);
                      return true;
                    }},
          Index{.name = "age",
                .cols = Col(kAge),
                .key =
                    [](Row r, std::string *out) {
                      keys::AppendInt(*out, r[kAge].i);
                      return false;
                    }},
      }};
}

std::unique_ptr<DB> OpenPeople() {
  auto db = std::make_unique<DB>(Options{.mode = Mode::kCellDelta, .bucket_bits = 4}, std::vector{PeopleSchema()});
  auto tx = db->Begin();
  EXPECT_TRUE(tx->Insert(0, A, Ints({1, 100, 30})).ok());
  EXPECT_TRUE(tx->Insert(0, B, Ints({2, 200, 40})).ok());
  EXPECT_TRUE(tx->Commit().ok());
  return db;
}

std::pair<std::string, std::string> AgeRange(int64_t lo, int64_t hi) {
  std::string l, h;
  keys::AppendInt(l, lo);
  keys::AppendInt(h, hi);
  return {l, h};
}

#define WANT_DUP(expr) WANT_CODE(expr, ::celltnx::Code::kDuplicateKey)

TEST(Index, Unique) {
  auto db = OpenPeople();
  auto tx = db->Begin();
  WANT_DUP(tx->Set(0, B, Col(kEmail), Vals(kEmail, 100)));
  WANT_DUP(tx->Insert(0, K(3), Ints({3, 100, 1})));
  // Moving A off 100 frees it within the transaction.
  MUST(tx->Set(0, A, Col(kEmail), Vals(kEmail, 101)));
  MUST(tx->Set(0, B, Col(kEmail), Vals(kEmail, 100)));
  MUST(tx->Set(0, A, Col(kEmail), Vals(kEmail, 200)));
  MUST(tx->Commit());
  MUST(db->CheckInvariants());

  // Concurrent claims of the same free key: the second commit conflicts.
  auto t1 = db->Begin(), t2 = db->Begin();
  MUST(t1->Set(0, A, Col(kEmail), Vals(kEmail, 500)));
  MUST(t2->Set(0, B, Col(kEmail), Vals(kEmail, 500)));
  MUST(t1->Commit());
  WANT_CONFLICT(t2->Commit());

  // A blind rewrite of the same value conflicts with a concurrent move away
  // and a claim of the value by another row.
  t1 = db->Begin();
  MUST(t1->Set(0, A, Col(kEmail), Vals(kEmail, 500)));
  t2 = db->Begin();
  MUST(t2->Set(0, A, Col(kEmail), Vals(kEmail, 600)));
  MUST(t2->Commit());
  auto t3 = db->Begin();
  MUST(t3->Insert(0, K(9), Ints({9, 500, 1})));
  MUST(t3->Commit());
  WANT_CONFLICT(t1->Commit());
  MUST(db->CheckInvariants());
}

TEST(Index, AbortedHandoffLeavesNoIndexOwner) {
  // The recorder runs after all nodes and buckets have been reserved.
  DB db({}, {PeopleSchema()});
  auto reader = db.Begin();
  auto writer = db.Begin();
  MUST(writer->Insert(0, A, Ints({1, 100, 30})));
  MUST(writer->Insert(0, B, Ints({2, 200, 40})));
  writer->on_install = [&](uint64_t) {
    EXPECT_EQ(db.CountRange(0, 0, "", "", 10), 0u);
    EXPECT_EQ(db.CountRange(0, 1, "", "", 10), 0u);
    throw std::bad_alloc();
  };
  EXPECT_THROW(writer->Install(), std::bad_alloc);
  EXPECT_EQ(db.LastCommitTs(), 0u);
  MUST(db.CheckInvariants());
  std::vector<Rec> rows;
  MUST(reader->IndexScan(0, 0, "", "", kAll, 0, nullptr, &rows));
  EXPECT_TRUE(rows.empty());
  MUST(reader->Insert(0, K(3), Ints({3, 100, 30})));
  MUST(reader->Commit());
  MUST(db.CheckInvariants());
}

TEST(Index, ClaimUndo) {
  auto db = OpenPeople();
  auto tx = db->Begin();
  MUST(tx->Set(0, A, Col(kAge), Vals(kAge, 50)));
  WANT_DUP(tx->Insert(0, K(3), Ints({3, 100, 1})));  // snapshot owner still holds it
  MUST(tx->Insert(0, "", Ints({3, 300, 1})));
  int sp = tx->Savepoint();
  MUST(tx->Delete(0, ""));
  MUST(tx->Set(0, A, Col(kEmail), Vals(kEmail, 300)));
  MUST(tx->Set(0, B, Col(kEmail), Vals(kEmail, 100)));
  WANT_DUP(tx->Insert(0, K(4), Ints({4, 300, 1})));
  tx->RollbackTo(sp);
  auto st = tx->Insert(0, K(4), Ints({4, 300, 1}));
  ASSERT_EQ(st.code(), Code::kDuplicateKey);
  EXPECT_EQ(st.error().owner, "");
  WANT_DUP(tx->Insert(0, K(4), Ints({4, 100, 1})));
  MUST(tx->Set(0, "", Col(kEmail), std::vector<Value>(3)));
  MUST(tx->Insert(0, K(4), Ints({4, 300, 1})));
  MUST(tx->Commit());
  MUST(db->CheckInvariants());
  tx = db->Begin(std::move(tx));
  MUST(tx->Insert(0, K(5), Ints({5, 400, 1})));
  WANT_DUP(tx->Set(0, K(5), Col(kEmail), Vals(kEmail, 300)));
}

TEST(Index, DistinctClaims) {
  int calls = 0;
  auto schema = PeopleSchema();
  auto &key = schema.indexes.front().key;
  key = [encode = key, &calls](Row r, std::string *out) {
    calls++;
    return encode(r, out);
  };
  DB db({}, {schema});
  auto tx = db.Begin();
  for (int n : {1000, 2000, 4000, 8000}) {
    for (int i = n == 1000 ? 0 : n / 2; i < n; i++) MUST(tx->Insert(0, K(i), Ints({i, i, 0})));
    ASSERT_EQ(calls, n);
  }
  MUST(tx->Commit());
  MUST(db.CheckInvariants());
}

TEST(Index, CursorStopsAtConsumedBucket) {
  for (int idx : {-1, 0}) {
    for (bool reverse : {false, true}) {
      for (bool before : {false, true}) {
        auto schema = PeopleSchema();
        schema.indexes[0].bucket_prefix = 9;
        int visited = 0;
        DB db(Options{.yield = [&] { visited++; }}, {schema});
        auto load = db.Begin();
        for (int i = 1; i <= 100; ++i) MUST(load->Insert(0, K(i), Ints({i, i, 0})));
        MUST(load->Commit());
        auto a = db.Begin(), b = db.Begin();
        Txn::Cursor cursor;
        visited = 0;
        MUST(a->OpenScan(0, idx, "", "", Col(kName), &cursor));
        Rec row;
        bool found;
        MUST(a->NextRow(&cursor, reverse, &row, &found));
        ASSERT_TRUE(found);
        EXPECT_EQ(row.pk, K(reverse ? 100 : 1));
        EXPECT_EQ(visited, 1);
        MUST(a->Set(0, K(50), Col(kAge), Vals(kAge, 5)));
        if (before) {
          int i = reverse ? 101 : 0;
          MUST(b->Insert(0, K(i), Ints({i, i, 0})));
        } else {
          MUST(b->Delete(0, K(reverse ? 1 : 100)));
        }
        MUST(b->Commit());
        if (before) {
          WANT_CONFLICT(a->Commit());
        } else {
          MUST(a->Commit());
        }
      }
    }
  }
}

TEST(Index, CursorDirectionsAndStatementView) {
  auto db = OpenPeople();
  auto tx = db->Begin();
  MUST(tx->Set(0, B, Col(kAge), Vals(kAge, 10)));
  MUST(tx->Insert(0, K(3), Ints({3, 300, 35})));
  tx->BeginStatement();
  Txn::Cursor c;
  MUST(tx->OpenScan(0, 1, "", "", kAll, &c));
  auto step = [&](bool reverse, int expected) {
    Rec row;
    bool found;
    MUST(tx->NextRow(&c, reverse, &row, &found));
    ASSERT_EQ(found, expected != 0);
    if (found) {
      EXPECT_EQ(row.pk, K(expected));
    }
  };
  step(false, 2);
  MUST(tx->Delete(0, A));
  MUST(tx->Insert(0, K(4), Ints({4, 400, 31})));
  step(false, 1);
  step(true, 2);
  step(true, 0);
  step(false, 2);
  step(false, 1);
  step(false, 3);
  step(false, 0);
  step(true, 3);
  step(true, 1);
  tx->EndStatement();
  std::vector<Rec> out;
  auto [lo, hi] = AgeRange(20, 36);
  MUST(tx->ScanRows(0, 1, lo, hi, kAll, &out));
  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0].pk, K(4));
  EXPECT_EQ(out[1].pk, K(3));
  MUST(tx->Commit());
  MUST(db->CheckInvariants());
}

TEST(Index, CursorValidatesExhaustedGap) {
  for (bool reverse : {false, true}) {
    for (bool empty : {false, true}) {
      auto db = OpenPeople();
      auto a = db->Begin(), b = db->Begin();
      Txn::Cursor c;
      auto [lo, hi] = AgeRange(empty ? 32 : 20, 38);
      MUST(a->OpenScan(0, 1, lo, hi, kAll, &c));
      bool found;
      Rec row;
      do {
        MUST(a->NextRow(&c, reverse, &row, &found));
      } while (found);
      MUST(a->Set(0, A, Col(kName), Vals(kName, 4)));
      MUST(b->Insert(0, K(4), Ints({4, 400, 35})));
      MUST(b->Commit());
      WANT_CONFLICT(a->Commit());
    }
  }
}

TEST(Index, Scan) {
  auto db = OpenPeople();
  auto tx = db->Begin();
  MUST(tx->Insert(0, K(3), Ints({3, 300, 35})));
  MUST(tx->Set(0, B, Col(kAge), Vals(kAge, 20)));
  auto [lo, hi] = AgeRange(25, 50);
  std::vector<Rec> recs;
  MUST(tx->IndexScan(0, 1, lo, hi, 0, Col(kName), nullptr, &recs));
  std::vector<int64_t> names;
  for (auto &r : recs) names.push_back(r.row[kName].i);
  EXPECT_EQ(names, (std::vector<int64_t>{1, 3}));
  MUST(tx->Commit());
  MUST(db->CheckInvariants());

  // A concurrent insert into the scanned range is a phantom.
  auto t1 = db->Begin(), t2 = db->Begin();
  MUST(t1->IndexScan(0, 1, lo, hi, 0, 0, nullptr, &recs));
  MUST(t1->Set(0, A, Col(kName), Vals(kName, 7)));
  MUST(t2->Insert(0, K(4), Ints({4, 400, 45})));
  MUST(t2->Commit());
  WANT_CONFLICT(t1->Commit());

  // So is moving a row into the range.
  t1 = db->Begin();
  t2 = db->Begin();
  MUST(t1->IndexScan(0, 1, lo, hi, 0, 0, nullptr, &recs));
  MUST(t1->Set(0, A, Col(kName), Vals(kName, 8)));
  MUST(t2->Set(0, B, Col(kAge), Vals(kAge, 26)));
  MUST(t2->Commit());
  WANT_CONFLICT(t1->Commit());
  MUST(db->CheckInvariants());
}

Schema PairSchema(bool unique) {
  return Schema{.name = "pairs", .cols = {"a", "b"},
                .indexes = {Index{.name = "ab", .cols = Col(0) | Col(1), .unique = unique,
                                  .key = [](Row row, std::string *key) {
                                    for (auto &v : row) {
                                      if (v.null()) keys::AppendNull(*key);
                                      else keys::AppendInt(*key, v.i);
                                    }
                                    return !row[0].null() && !row[1].null();
                                  }}}};
}

TEST(Index, PartialKeyClaims) {
  for (bool reverse : {false, true}) {
    for (bool nullable : {false, true}) {
      DB db({}, {PairSchema(true)});
      auto load = db.Begin();
      auto original = Ints({1, 1});
      if (nullable) original[1] = Value();
      MUST(load->Insert(0, A, original));
      MUST(load->Insert(0, B, Ints({2, 2})));
      MUST(load->Commit());
      auto a = db.Begin(), b = db.Begin();
      MUST(a->Set(0, A, Col(0), Ints({2, 0})));
      MUST(b->Set(0, A, Col(1), Ints({0, 2})));
      if (reverse) a.swap(b);
      MUST(a->Commit());
      WANT_CONFLICT(b->Commit());
      MUST(db.CheckInvariants());
    }
  }
}

TEST(Index, ExcludedPendingKey) {
  DB db({}, {PairSchema(false)});
  auto load = db.Begin();
  MUST(load->Insert(0, A, Ints({1, 1})));
  MUST(load->Commit());
  auto a = db.Begin(), b = db.Begin();
  MUST(a->Set(0, A, Col(0), Ints({2, 0})));
  std::string k;
  keys::AppendInt(k, 2);
  keys::AppendInt(k, 2);
  std::vector<Rec> out;
  MUST(a->IndexScan(0, 0, k, keys::Succ(k), 0, 0, nullptr, &out));
  EXPECT_TRUE(out.empty());
  MUST(b->Set(0, A, Col(1), Ints({0, 2})));
  MUST(b->Commit());
  WANT_CONFLICT(a->Commit());
}

TEST(Index, RejectDuplicateOnRestore) {
  DB db({}, {PairSchema(true)});
  Status st = db.Recover(42, [](const DB::Put &put) {
    put(0, A, Ints({2, 2}));
    put(0, B, Ints({2, 2}));
    return Status();
  });
  WANT_CODE(std::move(st), Code::kInternal);
  EXPECT_EQ(db.LastCommitTs(), 0u);
}

// Deltas on indexed columns read the column, so they never commute.
TEST(Index, IndexedDeltasConflict) {
  auto db = OpenPeople();
  auto t1 = db->Begin(), t2 = db->Begin();
  MUST(t1->Add(0, A, kAge, 1));
  MUST(t2->Add(0, A, kAge, 1));
  MUST(t2->Commit());
  WANT_CONFLICT(t1->Commit());
  MUST(db->CheckInvariants());
}

}  // namespace
}  // namespace celltnx::test
