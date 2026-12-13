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
with Lab_APEX; use Lab_APEX;
with System;
with System.Machine_Code;

package body Serial_RX is
   procedure Idle is
   begin
      System.Machine_Code.Asm ("wfi", Volatile => True);
   end Idle;

   Fault : Code with Volatile;
   procedure Fail (Reason : Code) with No_Return;
   procedure Fail (Reason : Code) is
   begin
      Fault := Reason;
      loop
         Idle;
      end loop;
   end Fail;

   procedure Last_Chance (Location : System.Address; Line : Integer)
     with Export, Convention => C,
          External_Name => "__gnat_last_chance_handler", No_Return;
   procedure Last_Chance (Location : System.Address; Line : Integer) is
      pragma Unreferenced (Location, Line);
   begin
      Fail (Code'Last);
   end Last_Chance;

   procedure Run is
      RX_Name : aliased constant String := "uart_in" & ASCII.NUL;
      TX_Name : aliased constant String := "updates_out" & ASCII.NUL;
      Link_Name : aliased constant String := "link_out" & ASCII.NUL;
      RX, TX, Link : Port_ID;
      Result : Code;
      Size : Word;
      Events : aliased array (1 .. 32) of Unsigned_16;
      Updates : aliased array (1 .. 32) of Unsigned_32;
      Active : aliased constant Unsigned_8 := 1;
      Next : Unsigned_32 := 192;

      procedure Check_Create is
      begin
         if Result /= OK and Result /= No_Action then
            Fail (Result);
         end if;
      end Check_Create;
   begin
      Create_Queue (RX_Name'Address, 64, 1, Destination, FIFO, RX, Result);
      Check_Create;
      Create_Queue (TX_Name'Address, 128, 32, Source, FIFO, TX, Result);
      Check_Create;
      Create_Sample (Link_Name'Address, 1, Source, 3_000_000_000, Link, Result);
      Check_Create;

      loop
         Receive (RX, 0, Events'Address, Size, Result);
         if Result = Not_Available then
            Idle;
         elsif Result /= OK or else Size not in 2 .. 64 or else Size mod 2 /= 0 then
            Fail (Result);
         else
            for I in 1 .. Integer (Size / 2) loop
               Updates (I) := 0;
               case Events (I) is
                  when 255 =>
                     Next := 0;
                  when 257 =>
                     Next := 192;
                  when 0 .. 254 =>
                     if Next < 192 then
                        Next := Next + 1;
                        Updates (I) := Shift_Left (Next, 8) or Unsigned_32 (Events (I));
                     end if;
                  when others =>
                     null;
               end case;
            end loop;

            Write_Sample (Link, Active'Address, 1, Result);
            if Result /= OK then
               Fail (Result);
            end if;
            loop
               Send (TX, Updates'Address, Size * 2, 0, Result);
               exit when Result /= Not_Available;
               Idle;
            end loop;
            if Result /= OK then
               Fail (Result);
            end if;
         end if;
      end loop;
   end Run;
end Serial_RX;
