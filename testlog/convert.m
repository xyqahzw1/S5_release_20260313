% 打开二进制文件（'rb' 模式表示以二进制格式读取）
fileID = fopen('esp32log3.txt', 'rb');
if fileID == -1
    error('无法打开文件！');
end

% 读取文件中的所有字节，使用 uint8 来表示无符号的 8 位整数
data = fread(fileID, inf, 'uint8');


data(data>=128)=data(data>=128)-256;
for i=1001:length(data)
    fprintf('%d,',data(i));
    if(mod(i,10)==0)
        fprintf('\n');
    end
end


% 关闭文件
fclose(fileID);