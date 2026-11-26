#include<iostream>
#include<inttypes.h>
#include<string>

#include<vector>
#include<unordered_map>
#include<unordered_set>

using namespace std;

struct Occurrence
{
    string word;
    uint64_t offset;
};


struct Candidate
{
    uint32_t documentID;
    uint64_t startOffset;
    uint64_t endOffset;

    vector<Occurrence> occurrences;
};

uint64_t readOffset(FILE *file);

vector<string> tokenizeQuery(const string& query);

void buildQueryIndex(const vector<string>& queryWords, const string& invertedIndexDir, unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>>& queryIndex, unordered_set<uint32_t>& documentSet);

void printQueryIndex(const unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>> &queryIndex, const unordered_set<uint32_t> &documentSet);

vector<Candidate> generateCandidates(const string& query, const vector<string>& queryWords, const unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>>& queryIndex, const unordered_set<uint32_t>& documentSet);

void removeRedundantOccurrences(Candidate& candidate, const vector<string>& queryWords);

void printCandidates(const vector<Candidate>& candidates);