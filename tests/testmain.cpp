#include <bitset>
#include <iostream>
#include <vector>

#include "../src/compressor.hpp"
#include "../src/decompressor.hpp"

struct MyWriter{
    std::vector<char> buffer;
    void write(char c){
        buffer.push_back(c);
    }
    void PrintBuffer(){
        for(auto c : buffer){
            std::bitset<8> bits{static_cast<unsigned char>(c)};
            std::cout << bits;
        }
        std::cout << "\n";
    }
    bool read(char &c){
        if(buffer.empty()){
            return false;
        }
        c = buffer.front();
        buffer.erase(buffer.begin());
        return true;
    }  
};

int main() {

    MyWriter out;
    BitWriter<MyWriter> bit_writer(out);
    Compressor<MyWriter> compressor(bit_writer, 1622548800); // Example header timestamp

    compressor.Compress(1622548830, 12.0);  // First data point
    compressor.Compress(1622548860, 12.5);  // Second data point
    compressor.Finish();
    out.PrintBuffer();

    bitreader<MyWriter> bit_reader(out);
    decompressor<MyWriter> decompressor(bit_reader);
    auto first = decompressor.decompress_first();
    if(first){
        std::cout << "First: " << first->time << ", " << first->value << "\n";
    } else {
        std::cout << "Error decompressing first: " << first.error().message << "\n";
    }   
    while (true) {
        auto next = decompressor.decompress_next();
        if (next) {
            std::cout << "Next: " << next->time << ", " << next->value << "\n";
        } else {
            if (next.error().code == BitReaderError::EndOfStream) {
                std::cout << "End of stream reached.\n";
            } else {
                std::cout << "Error decompressing next: " << next.error().message << "\n";
            }
            break;
        }
    }
    return 0;
}