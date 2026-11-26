#include <unicode/unistr.h>
#include <unicode/brkiter.h>
#include <unicode/errorcode.h>
#include <unicode/ubrk.h>
#include <algorithm>

using namespace icu;

#include "./lib.h"
#include <cmath>

vector<string> tokenizeQuery(const string &query)
{
    vector<string> words;

    UErrorCode status = U_ZERO_ERROR;

    BreakIterator *iterator =
        BreakIterator::createWordInstance(Locale::getEnglish(), status);

    if (U_FAILURE(status))
    {
        cerr << "Failed to create BreakIterator\n";
        return words;
    }

    UnicodeString text = UnicodeString::fromUTF8(query);

    iterator->setText(text);

    int32_t start = iterator->first();

    while (start != BreakIterator::DONE)
    {
        int32_t end = iterator->next();

        if (end == BreakIterator::DONE)
            break;

        int32_t ruleStatus = iterator->getRuleStatus();

        if (ruleStatus != UBRK_WORD_NONE)
        {
            UnicodeString word =
                text.tempSubStringBetween(start, end);

            string utf8Word;
            word.toUTF8String(utf8Word);

            words.push_back(utf8Word);
        }

        start = end;
    }

    delete iterator;

    return words;
}

void buildQueryIndex(const vector<string> &queryWords, const string &invertedIndexDir, unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>> &queryIndex, unordered_set<uint32_t> &documentSet)
{
    // Keep the original queryWords unchanged.
    // This set is ONLY used to avoid reading the same
    // inverted-index file multiple times.
    unordered_set<string> processedWords;

    for (const string &word : queryWords)
    {
        // If this word has already been processed,
        // do NOT read its inverted-index file again.
        if (!processedWords.insert(word).second)
            continue;

        string path = invertedIndexDir + "/" + word + ".txt";

        FILE *file = fopen(path.c_str(), "rb");

        if (file == nullptr)
        {
            cout << "This not exist " << path << endl;
            continue;
        }

        uint32_t documentID;
        uint32_t count;

        while (fread(&documentID, sizeof(uint32_t), 1,file) == 1)
        {
            if (fread(&count, sizeof(uint32_t), 1, file) != 1)
                break;

            documentSet.insert(documentID);
            for (uint32_t i = 0; i < count; i++)
            {
                uint64_t offset = readOffset(file);
                queryIndex[word][documentID].push_back(offset);
            }
        }

        fclose(file);
    }
}

vector<Candidate> generateCandidates(const string &query, const vector<string> &queryWords, const unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>> &queryIndex, const unordered_set<uint32_t> &documentSet)
{
    vector<Candidate> candidates;

    if (queryWords.empty())
        return candidates;

    size_t maxSpan = query.size() * 5;

    for (uint32_t documentID : documentSet)
    {
        vector<Occurrence> occurrences;
        unordered_set<string> uniqueWords(queryWords.begin(), queryWords.end());

        for (const string &word : uniqueWords)
        {
            auto wordIt = queryIndex.find(word);
            if (wordIt == queryIndex.end())
                continue;

            auto documentIt = wordIt->second.find(documentID);
            if (documentIt == wordIt->second.end())
                continue;

            for (uint64_t offset : documentIt->second)
                occurrences.push_back({word, offset});
        }

        if (occurrences.empty())
            continue;

        sort(occurrences.begin(), occurrences.end(), [](const Occurrence &a, const Occurrence &b) {
            return a.offset < b.offset;
        });

        occurrences.erase(unique(occurrences.begin(), occurrences.end(), [](const Occurrence &a, const Occurrence &b) {
            return a.offset == b.offset && a.word == b.word;
        }), occurrences.end());

        size_t left = 0;
        size_t bestLeft = 0;
        size_t bestRight = 0;
        size_t bestDistinct = 0;
        uint64_t bestSpan = numeric_limits<uint64_t>::max();

        unordered_map<string, size_t> wordCount;

        for (size_t right = 0; right < occurrences.size(); right++)
        {
            wordCount[occurrences[right].word]++;

            while (left <= right && occurrences[right].offset - occurrences[left].offset > maxSpan)
            {
                wordCount[occurrences[left].word]--;
                if (wordCount[occurrences[left].word] == 0)
                    wordCount.erase(occurrences[left].word);
                left++;
            }

            size_t distinctWords = wordCount.size();
            uint64_t span = occurrences[right].offset - occurrences[left].offset;

            if (distinctWords > bestDistinct || (distinctWords == bestDistinct && span < bestSpan))
            {
                bestDistinct = distinctWords;
                bestSpan = span;
                bestLeft = left;
                bestRight = right;
            }
        }

        if (bestDistinct == 0)
            continue;

        Candidate candidate;
        candidate.documentID = documentID;
        candidate.startOffset = occurrences[bestLeft].offset;
        candidate.endOffset = occurrences[bestRight].offset;

        for (size_t i = bestLeft; i <= bestRight; i++)
            candidate.occurrences.push_back(occurrences[i]);

        candidates.push_back(candidate);
    }

    return candidates;
}

void printCandidates(const vector<Candidate> &candidates)
{
    cout << "\n====================================\n";
    cout << "          CANDIDATE SEGMENTS\n";
    cout << "====================================\n";

    for (size_t i = 0; i < candidates.size(); i++)
    {
        const Candidate &candidate = candidates[i];

        cout << "\nCandidate " << i + 1 << endl;
        cout << "Document ID : " << candidate.documentID << endl;
        cout << "Start       : " << candidate.startOffset << endl;
        cout << "End         : " << candidate.endOffset << endl;
        cout << "Span        : "
             << candidate.endOffset - candidate.startOffset
             << endl;

        cout << "Occurrences : ";

        for (const auto &occurrence : candidate.occurrences)
        {
            cout << "("
                 << occurrence.word
                 << ", "
                 << occurrence.offset
                 << ") ";
        }

        cout << endl;
    }

    cout << "\n====================================\n";
}

void printQueryIndex(const unordered_map<string, unordered_map<uint32_t, vector<uint64_t>>> &queryIndex,const unordered_set<uint32_t> &documentSet)
{
    cout << "\n====================================\n";
    cout << "           QUERY INDEX\n";
    cout << "====================================\n";

    // Print inverted index with offsets
    for (const auto &wordEntry : queryIndex)
    {
        const string &word = wordEntry.first;

        cout << "\nWord : " << word << endl;

        for (const auto &docEntry : wordEntry.second)
        {
            uint32_t documentID = docEntry.first;
            const vector<uint64_t> &offsets = docEntry.second;

            cout << "  Document ID : " << documentID << endl;
            cout << "  Offsets     : ";

            for (size_t i = 0; i < offsets.size(); i++)
            {
                cout << offsets[i];

                if (i + 1 < offsets.size())
                    cout << ", ";
            }

            cout << endl;
        }
    }

    // Print document set
    cout << "\n====================================\n";
    cout << "       DOCUMENTS CONTAINING\n";
    cout << "          QUERY WORDS\n";
    cout << "====================================\n";

    cout << "Document IDs : ";

    for (uint32_t documentID : documentSet)
    {
        cout << documentID << " ";
    }

    cout << "\n====================================\n";
}

uint64_t nearestNeighborGap(const vector<Occurrence>& occurrences, int currentIndex, const unordered_set<string>& selectedWords, bool searchLeft)
{
    if (searchLeft)
    {
        for (int i = currentIndex - 1; i >= 0; i--)
        {
            if (selectedWords.count(occurrences[i].word))
            {
                return occurrences[currentIndex].offset -
                       occurrences[i].offset;
            }
        }
    }
    else
    {
        for (int i = currentIndex + 1;
             i < (int)occurrences.size();
             i++)
        {
            if (selectedWords.count(occurrences[i].word))
            {
                return occurrences[i].offset -
                       occurrences[currentIndex].offset;
            }
        }
    }

    return 0;
}

static uint64_t distanceBetween(uint64_t a, uint64_t b)
{
    return a > b ? a - b : b - a;
}

static int getQueryPosition(const string& word, const vector<string>& queryWords)
{
    for (size_t i = 0; i < queryWords.size(); i++)
    {
        if (queryWords[i] == word)
            return static_cast<int>(i);
    }

    return -1;
}

static bool maintainsOrder(const Occurrence& target,const vector<Occurrence>& selected, const vector<string>& queryWords)
{
    int targetPos = getQueryPosition(
        target.word,
        queryWords);

    if (targetPos < 0)
        return false;

    for (const auto& other : selected)
    {
        int otherPos = getQueryPosition(
            other.word,
            queryWords);

        if (otherPos < 0)
            continue;

        if (targetPos < otherPos &&
            target.offset > other.offset)
            return false;

        if (targetPos > otherPos &&
            target.offset < other.offset)
            return false;
    }

    return true;
}

static uint64_t distanceFromAnchors(const Occurrence& occurrence, const vector<Occurrence>& anchors)
{
    if (anchors.empty())
        return numeric_limits<uint64_t>::max();

    uint64_t best = numeric_limits<uint64_t>::max();

    for (const auto& anchor : anchors)
    {
        best = min(
            best,
            distanceBetween(
                occurrence.offset,
                anchor.offset));
    }

    return best;
}

static uint64_t totalDistanceFromAnchors(const Occurrence& occurrence, const vector<Occurrence>& anchors)
{
    uint64_t total = 0;

    for (const auto& anchor : anchors)
    {
        total += distanceBetween(
            occurrence.offset,
            anchor.offset);
    }

    return total;
}

void removeRedundantOccurrences(Candidate& candidate,const vector<string>& queryWords){
    if (candidate.occurrences.empty())
        return;

    unordered_map<string, vector<Occurrence>> grouped;

    for (const auto& occurrence : candidate.occurrences)
        grouped[occurrence.word].push_back(occurrence);

    vector<Occurrence> anchors;

    for (const auto& entry : grouped)
    {
        if (entry.second.size() == 1)
            anchors.push_back(entry.second[0]);
    }

    sort(
        anchors.begin(),
        anchors.end(),
        [](const Occurrence& a, const Occurrence& b)
        {
            return a.offset < b.offset;
        });

    uint64_t segmentStart = 0;
    uint64_t segmentEnd = 0;

    bool haveSegment = false;

    if (!anchors.empty())
    {
        segmentStart = anchors.front().offset;
        segmentEnd = anchors.front().offset;

        for (const auto& anchor : anchors)
        {
            segmentStart = min(
                segmentStart,
                anchor.offset);

            segmentEnd = max(
                segmentEnd,
                anchor.offset);
        }

        haveSegment = true;
    }

    uint64_t anchorSpan = 0;

    if (haveSegment)
        anchorSpan = segmentEnd - segmentStart;

    uint64_t reasonableDistance;

    if (anchorSpan == 0)
        reasonableDistance = 50;
    else
        reasonableDistance = anchorSpan;

    vector<Occurrence> result = anchors;

    for (const auto& entry : grouped)
    {
        const string& word = entry.first;

        const vector<Occurrence>& occurrences =
            entry.second;

        if (occurrences.size() <= 1)
            continue;

        double bestScore =
            numeric_limits<double>::max();

        int bestIndex = -1;

        for (size_t i = 0; i < occurrences.size(); i++)
        {
            const Occurrence& current =
                occurrences[i];

            uint64_t nearestDistance =
                distanceFromAnchors(
                    current,
                    anchors);

            uint64_t totalDistance =
                totalDistanceFromAnchors(
                    current,
                    anchors);

            bool insideSegment = false;

            if (haveSegment)
            {
                uint64_t expandedStart =
                    segmentStart > reasonableDistance
                        ? segmentStart - reasonableDistance
                        : 0;

                uint64_t expandedEnd =
                    segmentEnd + reasonableDistance;

                insideSegment =
                    current.offset >= expandedStart &&
                    current.offset <= expandedEnd;
            }

            bool orderOK =
                maintainsOrder(
                    current,
                    anchors,
                    queryWords);

            double score = 0.0;

            if (haveSegment)
            {
                if (!insideSegment)
                {
                    score += 1000000000.0;
                }

                score +=
                    static_cast<double>(
                        nearestDistance);

                score +=
                    static_cast<double>(
                        totalDistance) * 0.01;

                if (orderOK)
                    score -= 100.0;
            }
            else
            {
                score =
                    static_cast<double>(
                        nearestDistance);

                score +=
                    static_cast<double>(
                        totalDistance) * 0.01;

                if (orderOK)
                    score -= 100.0;
            }

            if (score < bestScore)
            {
                bestScore = score;
                bestIndex = static_cast<int>(i);
            }
        }

        if (bestIndex >= 0)
            result.push_back(
                occurrences[bestIndex]);
    }

    sort(
        result.begin(),
        result.end(),
        [](const Occurrence& a, const Occurrence& b)
        {
            if (a.offset != b.offset)
                return a.offset < b.offset;

            return a.word < b.word;
        });

    candidate.occurrences = result;

    if (!result.empty())
    {
        candidate.startOffset =
            result.front().offset;

        candidate.endOffset =
            result.back().offset;
    }
}