#include <iostream>

#include "./libraries/lib.h"

using namespace std;

int main()
{
    string query;

    cout << "Enter query: ";
    getline(cin, query);

    vector<string> queryWords = tokenizeQuery(query);
    unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>> queryIndex;
    unordered_set<uint32_t> documentSet;

    buildQueryIndex(queryWords, "./invertedIndex", queryIndex, documentSet);
    printQueryIndex(queryIndex, documentSet);

    vector<Candidate> candidates = generateCandidates(query, queryWords, queryIndex, documentSet);

    for (Candidate &candidate : candidates)
    {
        // cout << "\n========== BEFORE REMOVAL ==========\n";

        // cout << "Document ID : " << candidate.documentID << endl;
        // cout << "Start       : " << candidate.startOffset << endl;
        // cout << "End         : " << candidate.endOffset << endl;
        // cout << "Occurrences : ";

        // for (const auto &occ : candidate.occurrences)
        // {
        //     cout << "(" << occ.word << ", " << occ.offset << ") ";
        // }
        cout << endl;
        removeRedundantOccurrences(candidate, queryWords);
        // cout << "\n========== AFTER REMOVAL ==========\n";

        // cout << "Document ID : " << candidate.documentID << endl;
        // cout << "Start       : " << candidate.startOffset << endl;
        // cout << "End         : " << candidate.endOffset << endl;
        // cout << "Occurrences : ";

        // for (const auto &occ : candidate.occurrences)
        // {
        //     cout << "(" << occ.word << ", " << occ.offset << ") ";
        // }
        cout << endl;
    }

    printCandidates(candidates);
}