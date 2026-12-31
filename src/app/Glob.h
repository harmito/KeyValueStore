#pragma once

#include <vector>
#include <string_view>


inline bool glob_match(std::string_view pattern, std::string_view text){

    int n = pattern.size(), m = text.size();


    std::vector<int> prev(m + 1), cur(m + 1);
    prev[0] = 1;
    for(int i = 1; i <= n; i++){
        cur.assign(m + 1, 0);
        for(int j = 0; j <= m; j++){

            if(j){ // assume the string isn't empty
                if(pattern[i - 1] == text[j - 1]){
                    cur[j] |= prev[j-1];
                }
                if(pattern[i - 1] == '*'){
                    cur[j] |= prev[j-1] | cur[j-1] | prev[j];
                }
                if(pattern[i - 1] == '?'){
                    cur[j] |= prev[j-1];
                }
            }else{ // assume otherwise
                if(pattern[i - 1] == '*'){
                    cur[j] |= prev[j];
                }
            }
        }
        std::swap(prev, cur);
    }
    return (bool)prev[m];
}


  