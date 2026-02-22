#include<nlohmann/json.hpp>
using json = nlohmann::json;
enum request_type
{
    Start_Network_Cmd = 0,
    Send_email = 1,
    Get_ipv4 = 2,
    Set_ipv4 = 3,
    Get_ipv6 = 4,
    Set_ipv6 = 5,
    Get_dns = 6,
    Set_dns = 7,
    Get_email = 8,
    Set_email = 9,
    Get_ftp = 10,
    Set_ftp = 11,
    Get_http = 12,
    Set_http = 13,
    Get_https = 14,
    Set_https = 15,




    Start_Media_Cmd = 100,
    Get_audio = 101,
    Set_audio = 102,
    Get_video = 103,
    Set_video = 104,
    

};