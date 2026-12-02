#include <gba_systemcalls.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gba_base.h>
#include <gba_input.h>
#include <gba_dma.h>

#include "ezkernel.h"
#include "showcht.h"
#include "draw.h"
#include "ui_browser.h"
#include "Ezcard_OP.h"
#include "ez_define.h"


FM_CHT_LINE tmpCHTFS ;

u8 *pCHTbuffer = (u8*)(pReadCache + 0x2000); //patchbuffer


#define MAX_CHEAT 2000  //was 3000, which ran past the end of EWRAM
ST_entry pCHEAT[MAX_CHEAT]EWRAM_BSS;
u32 gl_cheat_count;

extern u16 gl_select_lang;

u16 gl_color_chtBG    = RGB(3,3,5);
//------------------------------------------------------------------


extern FIL gfile;
char buf[MAX_BUF_LEN]EWRAM_BSS;
char _paramv[MAX_BUF_LEN] EWRAM_BSS;
extern void Draw_select_icon(u32 X,u32 Y,u32 mode);
//------------------------------------------------------------------
//------------------------------------------------------------------
void Trim(char s[])
{
	int n;
	for(n = strlen(s) - 1; n >= 0; n--)
	{
		if(s[n]!=' ' && s[n]!='\t' && s[n]!='\n')
			break;
		s[n] = '\0';
	}
}
//------------------------------------------------------------------
void Get_KEY_val(FIL* file,char*KEY_section,char*KEY_secval,char getbuff[])
{
	int text_comment = 0;

	int in_section=0;
	//int keyval_count=0;

	char section[MAX_KEY_LEN] = {0};

	f_lseek(&gfile, 0x0);
	while(f_gets(buf, MAX_KEY_LEN, &gfile) != NULL)
	{
		Trim(buf);
    // to skip text comment with flags /* ...*/
    if (buf[0] != '#' && (buf[0] != '/' || buf[1] != '/'))
    {
			if (strstr(buf, "/*") != NULL)
			{
				text_comment = 1;
				continue;
			}
			else if (strstr(buf, "*/") != NULL)
			{
				text_comment = 0;
				continue;
			}
    }
    if (text_comment == 1)
	  {
			continue;
    }

		int buf_len = strlen(buf);
          
    // ignore and skip the line with first chracter '#', '=' or '/'
    if (buf_len <= 1 || buf[0] == '#' || buf[0] == '=' || buf[0] == '/')
    {
    	in_section =0;
        continue;
    }

		char _paramk[MAX_KEY_LEN] = {0}; 
		char _paramv[/*MAX_VAL_LEN*/MAX_KEY_LEN] = {0};

    int _kv=0, _klen=0, _vlen=0;
    int i = 0;

    int is_section=0;
    int section_len=0;
    //int _val_len=0;

    for (i=0; i<buf_len; ++i)
    {
      if (buf[i] == ' ')
          continue;

			if (buf[i] == '[')
			{
				is_section = 1;
				in_section = 0;
				
				memset(section,0,MAX_KEY_LEN);
				continue;
			}

			if(is_section == 1 && buf[i] != ']')
			{
				section[section_len++] = buf[i];
				continue;
			}
      else if (buf[i] == ']')
      {
          is_section = 0;
          in_section = 1;
          //_val_len = 0;
          break;
      }

			if(in_section ==1)
			{				
				// scan param key name
        if (_kv == 0 && buf[i] != '=')
        {
            if (_klen >= MAX_KEY_LEN)
                break;
            _paramk[_klen++] = buf[i];
            continue;
        }
        else if (buf[i] == '=')
        {
            _kv = 1;
            continue;
        }
	      	
	      // scan param key value
	      if (_vlen >= MAX_KEY_LEN || buf[i] == '#')
					break;
	                
	      _paramv[_vlen++] = buf[i];
	    }
	          
	  }
     //DEBUG_printf("KEY_section %s, section %s",KEY_section,section);	     
		if( strcmp(KEY_section,section)== 0)
		{
			if( strcmp(KEY_secval,_paramk) == 0)
			{
				strcpy(getbuff,_paramv); 

				return ;	
			}				
		}
		if (strcmp(_paramk, "")==0 || strcmp(_paramv, "")==0)
			continue;

		memset(buf,0,MAX_KEY_LEN) ;
  }
}
//------------------------------------------------------------------
u32 Get_CHT_val(FIL* file,char*KEY_section,char*KEY_secval/*,char getbuff[]*/)
{
	int text_comment = 0;

	int in_section=0;
	//int keyval_count=0;

	char section[MAX_KEY_LEN] = {0};

	f_lseek(&gfile, 0x0);
	while(f_gets(buf, MAX_BUF_LEN, &gfile) != NULL)
	{
		Trim(buf);
    // to skip text comment with flags /* ...*/
    if (buf[0] != '#' && (buf[0] != '/' || buf[1] != '/'))
    {
			if (strstr(buf, "/*") != NULL)
			{
				text_comment = 1;
				continue;
			}
			else if (strstr(buf, "*/") != NULL)
			{
				text_comment = 0;
				continue;
			}
    }
    if (text_comment == 1)
	  {
			continue;
    }

		int buf_len = strlen(buf);
		//DEBUG_printf("cht buf_len %x",buf_len);	    
          
    // ignore and skip the line with first chracter '#', '=' or '/'
    if (buf_len <= 1 || buf[0] == '#' || buf[0] == '=' || buf[0] == '/')
    {
    	in_section =0;
        continue;
    }

		char _paramk[MAX_KEY_LEN] = {0}; 
		//char _paramv[/*MAX_VAL_LEN*/MAX_KEY_LEN] = {0};

    int _kv=0, _klen=0, _vlen=0;
    int i = 0;

    int is_section=0;
    int section_len=0;
    //int _val_len=0;

    for (i=0; i<buf_len; ++i)
    {
      if (buf[i] == ' ')
          continue;

			if (buf[i] == '[')
			{
				is_section = 1;
				in_section = 0;
				
				memset(section,0,MAX_KEY_LEN);
				continue;
			}

			if(is_section == 1 && buf[i] != ']')
			{
				section[section_len++] = buf[i];
				continue;
			}
      else if (buf[i] == ']')
      {
          is_section = 0;
          in_section = 1;
          //_val_len = 0;
          break;
      }

			if(in_section ==1)
			{				
				// scan param key name
        if (_kv == 0 && buf[i] != '=')
        {
            if (_klen >= MAX_KEY_LEN)
                break;
            _paramk[_klen++] = buf[i];
            continue;
        }
        else if (buf[i] == '=')
        {
            _kv = 1;
            continue;
        }	      	
	      // scan param key value
	      if (_vlen >= MAX_BUF_LEN || buf[i] == '#')
					break;
	                
	      _paramv[_vlen++] = buf[i];
	    }
	          
	  }
	  _vlen--; //remove 0xd
	    
     //DEBUG_printf("KEY_section %s, section %s",KEY_section,section);	     
		if( strcmp(KEY_section,section)== 0)
		{
			if( strcmp(KEY_secval,_paramk) == 0)
			{
			  //0111 Multi-line
			  while(f_gets(buf, MAX_BUF_LEN, &gfile) != NULL)
				{
					Trim(buf);
			    // to skip text comment with flags /* ...*/
			    if (buf[0] != '#' && (buf[0] != '/' || buf[1] != '/'))
			    {
						if (strstr(buf, "/*") != NULL)
						{
							text_comment = 1;
							break;
						}
						else if (strstr(buf, "*/") != NULL)
						{
							text_comment = 0;
							break;
						}
			    }
			    if (text_comment == 1)
				  {
						break;
			    }

					int buf_len = strlen(buf);
					//DEBUG_printf("cht buf_len %x",buf_len);	    
			          
			    // ignore and skip the line with first chracter '#', '=' or '/'
			    if (buf_len <= 1 || buf[0] == '#' || buf[0] == '=' || buf[0] == '/')
			    {	    	
			        break;
			    }
			    for (i=0; i<buf_len; ++i)
		    	{
		     	 	if (buf[i] == '=')
		          goto endcht;
		      }
			    for (i=0; i<buf_len; ++i)
		    	{
						_paramv[_vlen++] = buf[i];
		      }
		       _vlen--; //remove 0xd
		      //DEBUG_printf("%x %x %x %x %x %x %x %x", buf[0],buf[1], buf[2],buf[3], buf[4],buf[5], buf[6],buf[7]);	
		      //wait_btn();
			    
			  }			  			  
			  endcht:
				return _vlen;	
			}				
		}
		if (strcmp(_paramk, "")==0 || strcmp(_paramv, "")==0)
			continue;

		memset(buf,0,MAX_KEY_LEN) ;
  }
  return 0;
}
//------------------------------------------------------------------
u32 Get_all_Section_val(FIL* file)
{
	char buf[MAX_sectionVAL_LEN];
	int text_comment = 0;

	int in_section=0;
	//char keyval[10][25];
	//int keyval_count=0;
	u32 Line = 0;


	char section[MAX_KEY_LEN] = {0};

	//fseek(file,0x0,SEEK_SET);
	f_lseek(&gfile, 0x0);
	while(f_gets(buf, MAX_sectionVAL_LEN, &gfile) != NULL)
	{
		memset(tmpCHTFS.LINEname,0x00,MAX_KEY_LEN);
		Trim(buf);
		// to skip text comment with flags /* ...*/
		if(buf[0] == '-'  && buf[1] == '-')
			break;
		if (buf[0] != '#' && (buf[0] != '/' || buf[1] != '/'))
		{
		    if (strstr(buf, "/*") != NULL)
		    {
		        text_comment = 1;
		        continue;
		    }
		    else if (strstr(buf, "*/") != NULL)
		    {
		        text_comment = 0;
		        continue;
		    }
		}
		if (text_comment == 1)
		{
		    continue;
		}

		int buf_len = strlen(buf);            
		
		// ignore and skip the line with first chracter '#', '=' or '/'
		if (buf_len <= 1 || buf[0] == '#' || buf[0] == '=' || buf[0] == '/')
		{
			in_section =0;
		    continue;
		}
		char _paramk[MAX_KEY_LEN] = {0}; 
		//char _paramv[MAX_sectionVAL_LEN] = {0};

		int _kv=0, _klen=0, _vlen=0;
		int i = 0;

		int is_section=0;
		int section_len=0;
		//int _val_len=0;

		for (i=0; i<buf_len; ++i)
		{
			if (buf[i] == ' ')
				continue;

			if (buf[i] == '[')
			{
				is_section = 1;
				in_section = 0;
				
				memset(section,0,MAX_KEY_LEN);
				continue;
			}

			if(is_section == 1 && buf[i] != ']')
			{
				section[section_len++] = buf[i];
				continue;
			}
      else if (buf[i] == ']')
      {      	
      	memcpy(tmpCHTFS.LINEname,section,section_len);      	
      	tmpCHTFS.is_section = 1;
      	tmpCHTFS.len = section_len;
      	tmpCHTFS.select =0;
      	
      	dmaCopy(&tmpCHTFS,&((FM_CHT_LINE*)pCHTbuffer)[Line], sizeof(FM_CHT_LINE));
      	
      	Line++;
      	//if(Line==10)return;
        is_section = 0;
        in_section = 1;
        //_val_len = 0;
        break;
      }
					
			if(in_section ==1)
			{								
        // scan param key name
        if (_kv == 0 && buf[i] != '=')
        {
            if (_klen >= MAX_KEY_LEN)
                break;
            _paramk[_klen++] = buf[i];
            continue;
        }
        else if (buf[i] == '=')
        {
      		//DEBUG_printf(":%s ",_paramk);
      		memcpy(tmpCHTFS.LINEname,_paramk,_klen);      		
      		tmpCHTFS.is_section = 0; 
      		
      		tmpCHTFS.select =0;  
      			     		        		
          _kv = 1;
          continue;
        }
        else{
		      /*
		      // scan param key value
		      if (_vlen >= MAX_VAL_LEN || buf[i] == '#')
		                break;
		                
		      _paramv[_vlen++] = buf[i];
		      */
	    	}
      }
            
		}	
		if(_kv ==1)
		{	
			tmpCHTFS.len = _vlen;
			//memcpy(tmpCHTFS.KEY_val,_paramv,_vlen);    
			dmaCopy(&tmpCHTFS,&((FM_CHT_LINE*)pCHTbuffer)[Line], sizeof(FM_CHT_LINE));
			Line++;
		}
  }
	return Line;
}
//------------------------------------------------------------------
void Show_KEY_val(u32 total,u32 Select,u32 showoffset)
{
	u32 line;
	u32 need_show = (total < 10) ? total : 10;
	for(line = 0; line < need_show; line++)
	{
		FM_CHT_LINE *e = &((FM_CHT_LINE*)pCHTbuffer)[showoffset + line];
		int y = 18 + line * 13;
		u32 selected = (line == Select);
		UI_fill(0, y, 237, 13, selected ? C_SEL_BG : C_BG);
		if(e->is_section == 1)
		{
			//group heading: dim name, then a rule to the right
			u32 n = UI_text(e->LINEname, 8, y + 1, 200, C_DIM);
			u32 w = 0, i;
			for(i = 0; i < n; i += (((u8)e->LINEname[i]) < 0x80) ? 1 : 2)
				w += (((u8)e->LINEname[i]) < 0x80) ? 6 : 12;
			if(8 + w + 6 < 230) UI_fill(8 + w + 6, y + 6, 230 - (8 + w + 6), 1, C_LINE);
		}
		else
		{
			if(selected) UI_fill(0, y, 2, 13, C_ACCENT);
			//one option per group can be on: a round marker
			UI_fill(15, y + 3, 5, 7, e->select ? C_ACCENT : C_LINE);
			UI_fill(14, y + 4, 7, 5, e->select ? C_ACCENT : C_LINE);
			if(!e->select) UI_fill(16, y + 5, 3, 3, selected ? C_SEL_BG : C_BG);
			UI_text(e->LINEname, 26, y + 1, 206, selected ? C_SEL_TEXT : (e->select ? C_ACCENT : C_TEXT));
		}
	}
	//scroll position
	UI_fill(238, 18, 1, 130, C_BG);
	if(total > 10){
		int bar = 130 * 10 / total;
		if(bar < 6) bar = 6;
		int pos = (130 - bar) * showoffset / (total - 10);
		UI_fill(238, 18, 1, 130, C_LINE);
		UI_fill(238, 18 + pos, 1, bar, C_DIM);
	}
}
//------------------------------------------------------------------
unsigned long str2hex( char*str)
{
	unsigned long sum=0;
	unsigned long i;
	int len = strlen(str);
	
	if(len >8) return 0;
	for(i=0;i<len;i++)
	{
		if(str[i] >= '0' && str[i] <= '9')
			sum = sum*16 + str[i]-'0';
		else if(str[i] >= 'a' && str[i] <= 'f')
			sum = sum*16 + str[i]-0x57;
		else if(str[i] >= 'A' && str[i] <= 'F')
			sum = sum*16 + str[i]-0x37;										
	}
	return sum;
}
//------------------------------------------------------------------
void Analyze_KEYVAL(FIL* file,u32 total)
{
	u32 tol,i;
	u32 buflen;
	//u32 entry;
	//u32 address;
	u32 address_len;
	u32 val_len;
	char address_buf[8];
	char val_buf[3];
	u32 is_val;
	u32 is_address;
	u32 address_add;
	//char BUF_val[256];
	
	//DEBUG_printf("total %x  ",total);
	gl_cheat_count=0;
		
	if(total)
	{		
	}
	for(tol=0;tol<total;tol++)
	{
		
		if( ((FM_CHT_LINE*)pCHTbuffer)[tol].select == 1)
		{						
			u32 current_select = tol-1;
			while(((FM_CHT_LINE*)pCHTbuffer)[current_select].is_section != 1)						
			{
				current_select--;
			}
			//DEBUG_printf("section %s  ", ((FM_CHT_LINE*)pCHTbuffer)[current_select].LINEname);										
			buflen= Get_CHT_val(&gfile,((FM_CHT_LINE*)pCHTbuffer)[current_select].LINEname,((FM_CHT_LINE*)pCHTbuffer)[tol].LINEname);
																																				
			address_len=0;
			is_val = 0;
			is_address = 1;
			address_add = 0;
			memset(address_buf,0x00,8);
			for(i=0;i<buflen;i++)
			{
	      if (_paramv[i] == ' '){
	          continue;
				}
				else if (_paramv[i] == ','){						
					if(is_address==1)	//first ','
					{					
						is_address = 0;											 
					}
					else{	//next ','
						//DEBUG_printf(",0x%x =%x", str2hex(address_buf)+address_add,str2hex(val_buf));
						ST_entry cheat = { str2hex(address_buf)+address_add,str2hex(val_buf) };
						if(gl_cheat_count < MAX_CHEAT) pCHEAT[gl_cheat_count++] = cheat;
		
						address_add++;
					}
					val_len=0;
					memset(val_buf,0x00,3);	
					is_val = 1;
					continue;
				}
				else if(_paramv[i] == ';'){
					ST_entry cheat = { str2hex(address_buf)+address_add,str2hex(val_buf) };
					if(gl_cheat_count < MAX_CHEAT) pCHEAT[gl_cheat_count++] = cheat;	
					
					
					is_val = 0;
					is_address = 1;
					address_add=0;
					memset(address_buf,0x00,8);
					address_len=0;				
					continue;
				}
				
				if(is_val){
					val_buf[val_len++] = _paramv[i];
				}
				else{
					address_buf[address_len++] = _paramv[i];
				}							
			}
			ST_entry cheat = { str2hex(address_buf)+address_add,str2hex(val_buf) };
			if(gl_cheat_count < MAX_CHEAT) pCHEAT[gl_cheat_count++] = cheat;
						
		}
	}
}
//------------------------------------------------------------------
u32 Check_count(u32 all_count)
{
	u32 count=0;
	u32 Line;
	for(Line=0;Line<all_count;Line++)
	{
		if(strcmp( ((FM_CHT_LINE*)pCHTbuffer)[Line].LINEname,"GameInfo")==0)
			break;
			
		count++;	
		//if(count>512)
			//break;
	}
	return count;
}
//------------------------------------------------------------------
unsigned char HexToChar(unsigned char bChar)  
{  
    if((bChar>=0x30)&&(bChar<=0x39))  
    {  
        bChar -= 0x30;  
    }  
    else if((bChar>=0x41)&&(bChar<=0x46)) // Capital  
    {  
        bChar -= 0x37;  
    }  
    else if((bChar>=0x61)&&(bChar<=0x66)) //littlecase  
    {  
        bChar -= 0x57;  
    }  
    else   
    {  
        bChar = 0xff;  
    }  
    return bChar;  
}  
//------------------------------------------------------------------
u32 Change2cht_folder(u32 chtname)
{
	TCHAR chtnamebuf[100];
	u32 res;
	TCHAR* folder_name;
	TCHAR currentpath[256];
	memset(currentpath,00,256);
	
	memset(chtnamebuf,0x00,100);
	sprintf(chtnamebuf,"%d%d%d%d",HexToChar(((u8*)&chtname)[0]),HexToChar(((u8*)&chtname)[1]),HexToChar(((u8*)&chtname)[2]),HexToChar(  ((u8*)&chtname)[3] )  );
	u32 num=atoi(chtnamebuf);
	//DEBUG_printf("num =%d", num);					
	if(num < 200){
		folder_name = (TCHAR*)"0000";
	}
	else if(num < 400){
		folder_name = (TCHAR*)"0200";
	}
	else if(num < 600){
		folder_name = (TCHAR*)"0400";
	}			
	else if(num < 800){
		folder_name = (TCHAR*)"0600";
	}
	else if(num < 1000){
		folder_name = (TCHAR*)"0800";
	}
	else if(num < 1200){
		folder_name = (TCHAR*)"1000";
	}			
	else if(num < 1400){
		folder_name = (TCHAR*)"1200";
	}	
	else if(num < 1600){
		folder_name = (TCHAR*)"1400";
	}
	else if(num < 1800){
		folder_name = (TCHAR*)"1600";
	}			
	else if(num < 2000){
		folder_name = (TCHAR*)"1800";
	}				
	else if(num < 2200){
		folder_name = (TCHAR*)"2000";
	}
	else if(num < 2400){
		folder_name = (TCHAR*)"2200";
	}			
	else if(num < 2600){
		folder_name = (TCHAR*)"2400";
	}	
	else if(num < 2800){
		folder_name = (TCHAR*)"2600";
	}				
	else {
		folder_name = (TCHAR*)"2800";
	}						
	
	
	if(gl_select_lang == 0xE1E1)//english
	{
		sprintf(currentpath,CHEAT_FOLDER "/Eng/%s",folder_name);
	}
	else{		
		sprintf(currentpath,CHEAT_FOLDER "/Chn/%s",folder_name);
	}
	res=f_chdir(currentpath);		
	return res;
}
//------------------------------------------------------------------
u32 Check_cheat_file(TCHAR *gamefilename)
{
	u32 res;
	UINT ret;
	TCHAR chtnamebuf[100];	
	u32 filesize;
	u32 GAMEID=0;
	u32 i;

	res = f_open(&gfile, gamefilename, FA_READ);
	if(res == FR_OK)
	{
		f_lseek(&gfile, 0xAC);
		f_read(&gfile, &GAMEID, 4, (UINT *)&ret);
		f_close(&gfile);
		if(GAMEID==0) return 0;
	}
	
	memcpy(chtnamebuf,gamefilename,100);
	u32 len=strlen(chtnamebuf);
	chtnamebuf[len-3] = 'c';
	chtnamebuf[len-2] = 'h';
	chtnamebuf[len-1] = 't';	
	
	res=f_chdir(CHEAT_FOLDER);
	if(res != FR_OK){
		return 0;
	}
	
	res = f_open(&gfile,chtnamebuf, FA_OPEN_EXISTING);	
	//f_chdir(currentpath);
	if(res == FR_OK)//have a cht file
	{
		f_close(&gfile);
		return 0x0000FFFF;
	}					
	else
	{			
		res = f_open(&gfile,"GameID2cht.bin", FA_READ);
		u32* tempbuff = (u32*)(pReadCache);
		if(res == FR_OK)//have a file
		{
			filesize = f_size(&gfile);
			if(filesize > 0x10000) filesize=0x10000;
			f_lseek(&gfile, 0x0);
			f_read(&gfile, tempbuff, filesize, &ret);//pReadCache max 0x20000 Byte

			for(i=0;i<filesize/4;i+=2)
			{
				
				if(tempbuff[i]== GAMEID)
				{
					f_close(&gfile); 
					
					u32 chtname= ((u32*)tempbuff)[i+1];

					res=Change2cht_folder(chtname);
					if(res!=0)return 0;
					memset(chtnamebuf,0x00,100);
					sprintf(chtnamebuf,"%d%d%d%d.cht",HexToChar(((u8*)&chtname)[0]),HexToChar(((u8*)&chtname)[1]),HexToChar(((u8*)&chtname)[2]),HexToChar(  ((u8*)&chtname)[3] )  );			
					res = f_open(&gfile,chtnamebuf, FA_OPEN_EXISTING);	

					if(res == FR_OK)//have a cht file
					{					
						f_close(&gfile);							
						return chtname;
					}
					else{
						return 0;
					}
				}
			}			
		}
		return 0;
	}	
}
//---------------------------------------------------------------------------------
void Show_num(u32 totalcount,u32 select)
{
	char msg[20];
	sprintf(msg,"%lu/%lu",select,totalcount);
	UI_fill(184, 0, 56, 15, C_HEADER);
	UI_text(msg, 236 - strlen(msg) * 6, 2, 56, C_DIM);
}
//------------------------------------------------------------------
//Opens the game's cheat file in gfile.
static u32 cht_open(TCHAR *gamefilename,u32 havecht)
{
	u32 res;
	TCHAR chtnamebuf[100];
	if(havecht == 0x0000FFFF)
	{
		res=f_chdir(CHEAT_FOLDER);
		if(res != FR_OK){
			return res;
		}	
		memcpy(chtnamebuf,gamefilename,100);	
		u32 len=strlen(chtnamebuf);
		chtnamebuf[len-3] = 'c';
		chtnamebuf[len-2] = 'h';
		chtnamebuf[len-1] = 't';			
	}
	else
	{
		Change2cht_folder(havecht);
		u8* chtmode;
		chtmode = (u8*)&havecht;
		sprintf(chtnamebuf,"%d%d%d%d.cht",HexToChar(chtmode[0]),HexToChar(chtmode[1]),HexToChar(chtmode[2]),HexToChar(chtmode[3]));
	}	
	return f_open(&gfile,chtnamebuf, FA_READ);
}

//---------------------------------------------------------------------------------
//Cheats kept per game when "Remember launch" is on: SAVER/<name>.chs holds the
//number of chosen lines (u16) and then their line numbers (u16 each).
#define CHS_MAX 64

static void chs_name(TCHAR *out, const TCHAR *gamefilename)
{
	snprintf(out, 160, SAVER_FOLDER "/%s", gamefilename);
	char *dot = strrchr(out, '.');
	if(dot && dot > strrchr(out, '/')) strcpy(dot, ".chs");
	else strcat(out, ".chs");
}

static void Save_cht_selection(const TCHAR *gamefilename, u32 all_count)
{
	TCHAR name[160];
	u16 lines[CHS_MAX + 1];
	u32 i, n = 0;
	UINT bw;
	FIL f;
	for(i = 0; i < all_count && n < CHS_MAX; i++){
		FM_CHT_LINE *l = &((FM_CHT_LINE*)pCHTbuffer)[i];
		if(l->select == 1 && l->is_section != 1) lines[1 + n++] = i;
	}
	chs_name(name, gamefilename);
	if(!n){ f_unlink(name); return; }
	lines[0] = n;
	if(f_open(&f, name, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	f_write(&f, lines, (n + 1) * 2, &bw);
	f_close(&f);
}

//Marks the cheats chosen last time in the loaded list. Returns 1 if there were any.
static u32 chs_apply(const TCHAR *gamefilename, u32 all_count)
{
	TCHAR name[160];
	u16 lines[CHS_MAX + 1];
	UINT br = 0;
	FIL f;
	u32 i;
	chs_name(name, gamefilename);
	if(f_open(&f, name, FA_READ) != FR_OK) return 0;
	f_read(&f, lines, sizeof(lines), &br);
	f_close(&f);
	if(br < 2 || lines[0] == 0 || lines[0] > CHS_MAX || br < (u32)(lines[0] + 1) * 2) return 0;
	for(i = 0; i < all_count; i++) ((FM_CHT_LINE*)pCHTbuffer)[i].select = 0;
	for(i = 0; i < lines[0]; i++){
		u32 l = lines[1 + i];
		if(l < all_count && ((FM_CHT_LINE*)pCHTbuffer)[l].is_section != 1)
			((FM_CHT_LINE*)pCHTbuffer)[l].select = 1;
	}
	return 1;
}

//Turns on the cheats chosen last time. Returns how many cheat codes that gives.
u32 Load_cht_selection(TCHAR *gamefilename, u32 havecht)
{
	if(cht_open(gamefilename, havecht) != FR_OK) return 0;
	u32 all_count = Get_all_Section_val(&gfile);
	if(all_count) all_count = Check_count(all_count);
	if(!all_count || !chs_apply(gamefilename, all_count)){
		f_close(&gfile);
		return 0;
	}
	Analyze_KEYVAL(&gfile, all_count);
	f_close(&gfile);
	return gl_cheat_count;
}

//------------------------------------------------------------------
void Open_cht_file(TCHAR *gamefilename,u32 havecht)
{
	u32 res;
	char msg[128];

	char buffer[127]={0};
		
	res = cht_open(gamefilename, havecht);

	if(res == FR_OK)//have a cht file
	{		
		UI_header("");
		UI_fill(0, 148, 240, 12, C_HEADER);
		UI_fill(0, 148, 240, 1, C_LINE);
		UI_text("A On/off     </> Page     B Done", 4, 149, 232, C_DIM);

		Get_KEY_val(&gfile,"GameInfo","Name",buffer);
		sprintf(msg,"%s ",buffer);
		
		UI_text(msg, 10, 2, 170, C_TEXT);
		
		u32 all_count = Get_all_Section_val(&gfile);
		u32 Select = 1;
		u32 showoffset = 0;
		u32 re_show = 2;
			
		if(all_count)
		{
			all_count = Check_count(all_count);//cut from "GameInfo"
			if(Read_SET_info(assress_remember_launch) == 1)
				chs_apply(gamefilename, all_count);
			setRepeat(15,1);		
			while(1)//3
			{
				VBlankIntrWait();
				VBlankIntrWait();	
				if(re_show)
				{
					if(re_show>1)
					{
						UI_fill(0, 16, 240, 132, C_BG);
					}
					Show_KEY_val(all_count,Select,showoffset);
					Show_num(all_count,Select+showoffset+1);
					re_show = 0;
				}								
				scanKeys();
				u16 keysdown  = keysDown();
				u16 keysup = keysUp();
				u16 keysrepeat = keysDownRepeat();	
								
				if (keysrepeat & KEY_DOWN) {
					if (Select + showoffset+1 < (all_count )) {
		        if ( Select > 8 ){
		          if ( Select == 9 ) {
		            showoffset++;
          			if( ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section==1){
          				showoffset++;
          			}		            
		            re_show=2;
		          }
		        }else{
		          Select++;
		          re_show=1;
		          if( ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section==1){
		          	Select++;
				        if ( Select > 9 ){
				        		Select--;
				            showoffset++;

				            
				            re_show=2;
				        }
		          }		          
		        }

					}
					
				}
				else if(keysrepeat & KEY_UP)
				{
					if (Select ) {
						Select--;
  					if((showoffset==0)&& (Select==0)){
  						if( ((FM_CHT_LINE*)pCHTbuffer)[Select].is_section==1){
  							Select=1;
  						}
  					}	
  					
						if( ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section==1){
							if(Select)
	          		Select--;
	          }						
						re_show=1;
					}else{
						if (showoffset){
							showoffset--;
    					if(showoffset==0){
    						if( ((FM_CHT_LINE*)pCHTbuffer)[0].is_section==1){
    							Select=1;
    						}
    					}						
							
        			if( ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section==1){
        				if(showoffset){
        					showoffset--;
        					if(showoffset==0){
        						if( ((FM_CHT_LINE*)pCHTbuffer)[0].is_section==1){
        							Select=1;
        						}
        					}
        				}
        			}	
							re_show=2;
						}
					}
				}
				else if(keysrepeat & KEY_LEFT)
				{
			    if ( showoffset )
			    {
			      if ( showoffset > 9 )
			        showoffset -= 10;
			      else
			        showoffset = 0;

						if( ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section==1){
							Select--;
						}
			      re_show=2;
			    }
			    else{
			    	if(Select>1){
			    		Select=1;
			    		re_show=1;
			   	 	}
			    }
				}
				else if(keysrepeat & KEY_RIGHT)
				{
		      if ( showoffset + 10 < all_count )
		      {
		        if ( showoffset + 20 <= all_count )
		          showoffset += 10;
		        else
		          showoffset = all_count - 10;
		          
						if( ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section==1){
							showoffset--;
						}
						re_show=2;
		      }
				}
				else if(keysdown & KEY_A)
				{
					if(((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].is_section != 1)
					{
						u32 current_select = showoffset+Select-1;
						while(((FM_CHT_LINE*)pCHTbuffer)[current_select].is_section != 1)						
						{
							((FM_CHT_LINE*)pCHTbuffer)[current_select--].select = 0;
						}
						current_select = showoffset+Select+1;
						while(((FM_CHT_LINE*)pCHTbuffer)[current_select].is_section != 1)						
						{
							((FM_CHT_LINE*)pCHTbuffer)[current_select++].select = 0;
						}		
						
						u8 select	= ((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].select;
						((FM_CHT_LINE*)pCHTbuffer)[showoffset+Select].select = !select;
					
						re_show=1;
					}
				}
				else if(keysup & KEY_B)
				{
					Analyze_KEYVAL(&gfile,all_count);
					if(Read_SET_info(assress_remember_launch) == 1)
						Save_cht_selection(gamefilename, all_count);
					break;
				}				
			}
		}
	}					
	f_close(&gfile);	
}
