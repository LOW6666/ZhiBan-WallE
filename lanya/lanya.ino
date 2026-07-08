#include <SoftwareSerial.h>

// 定义LED引脚，Uno板载LED通常是13
const int ledPin = 13; 

// 定义软串口引脚，RX为8，TX为9 (接蓝牙模块的TXD和RXD)
// 注意交叉连接：Uno的RX(8) 接 蓝牙的TXD，Uno的TX(9) 接 蓝牙的RXD
SoftwareSerial mySerial(8, 9); // RX, TX

void setup()
{
  // 初始化硬件串口(用于电脑监视器调试)，波特率9600即可
  Serial.begin(9600);
  
  // 初始化软串口(用于蓝牙通信)，波特率需与蓝牙模块一致
  mySerial.begin(9600); 
  
  // 初始化LED引脚为输出
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);
  
  // 提示信息打印到电脑监视器
  Serial.println("系统启动，软串口就绪"); 
  // 如果蓝牙模块也需要收到提示，可以用mySerial.println
  mySerial.println("蓝牙连接正常"); 
}

void loop() 
{
  // 检测软串口(蓝牙)是否有数据
  if (mySerial.available()) 
  {
    char X = mySerial.read(); // 读取数据
    
    // 回显收到的数据
    // 1. 发回给蓝牙（手机会收到）
    mySerial.print(X); 
    // 2. 发给电脑监视器（方便调试看）
    Serial.print(X);

    // 判定如果收到"Q"或"q"，令灯闪烁
    if (X == 'Q' || X == 'q') 
    {
      // 闪烁3次
      for(int i = 0; i < 3; i++) {
        digitalWrite(ledPin, HIGH); // 亮
        delay(200);
        digitalWrite(ledPin, LOW);  // 灭
        delay(200);
      }
    }
  }
}
