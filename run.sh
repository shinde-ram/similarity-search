
g++ preprocess/inverted_index.cpp libraries/file.cpp -std=c++17 -o inverted_index $(pkg-config --cflags --libs icu-uc icu-i18n)
g++ main.cpp libraries/retriveOffsets.cpp libraries/file.cpp -o main  $(pkg-config --cflags --libs icu-uc)

./inverted_index
./main
