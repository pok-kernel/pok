--                               POK header
--
-- The following file is a part of the POK project. Any modification should
-- be made according to the POK licence. You CANNOT use this file or a part
-- of a file for your own project.
--
-- For more information on the POK licence, please see our LICENCE FILE
--
-- Please follow the coding guidelines described in doc/CODING_GUIDELINES
--
--                                      Copyright (c) 2007-2026 POK team

-- Copyright (c) 2026 POK team
with Interfaces; use Interfaces;
with System; use System;

package Lab_APEX with Pure is
   subtype Word is Integer_32;
   subtype Port_ID is Word;
   subtype Time is Integer_64;
   -- The ARM EABI C enums in this interface occupy one byte.
   subtype Code is Unsigned_8;
   OK : constant Code := 0;
   No_Action : constant Code := 1;
   Not_Available : constant Code := 2;
   Source : constant Code := 0;
   Destination : constant Code := 1;
   FIFO : constant Code := 0;
   Valid : constant Code := 1;

   procedure Create_Queue
     (Name : Address; Size, Depth : Word; Direction, Discipline : Code;
      Port : out Port_ID; Result : out Code)
     with Import, Convention => C, External_Name => "CREATE_QUEUING_PORT";
   procedure Send
     (Port : Port_ID; Data : Address; Size : Word; Timeout : Time;
      Result : out Code)
     with Import, Convention => C, External_Name => "SEND_QUEUING_MESSAGE";
   procedure Receive
     (Port : Port_ID; Timeout : Time; Data : Address; Size : out Word;
      Result : out Code)
     with Import, Convention => C, External_Name => "RECEIVE_QUEUING_MESSAGE";

   procedure Create_Sample
     (Name : Address; Size : Word; Direction : Code; Refresh : Time;
      Port : out Port_ID; Result : out Code)
     with Import, Convention => C, External_Name => "CREATE_SAMPLING_PORT";
   procedure Write_Sample
     (Port : Port_ID; Data : Address; Size : Word; Result : out Code)
     with Import, Convention => C, External_Name => "WRITE_SAMPLING_MESSAGE";
   procedure Read_Sample
     (Port : Port_ID; Data : Address; Size : out Word; Validity : out Code;
      Result : out Code)
     with Import, Convention => C, External_Name => "READ_SAMPLING_MESSAGE";
end Lab_APEX;
